#ifdef __linux__
#define _BSD_SOURCE 1
#define _DEFAULT_SOURCE 1
#define _POSIX_C_SOURCE 2
#endif
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <ctype.h>
#include <errno.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <getopt.h>
#include "libunshield.h"
#include "names.h"
#ifdef HAVE_CONFIG_H
#include "lib/unshield_config.h"
#endif
#if HAVE_FNMATCH
#include <fnmatch.h>
#endif

#ifndef VERSION
#define VERSION "Unknown"
#endif

#define FREE(ptr)       { if (ptr) { free(ptr); ptr = NULL; } }

#ifdef _WIN32
  #include <direct.h>
  #include <io.h>
  #include <sys/utime.h>
  #define utimbuf _utimbuf
  #define utime _utime
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
  #ifndef PATH_MAX
    #define PATH_MAX _MAX_PATH
  #endif
#else
  #include <limits.h>
  #include <utime.h>
#endif

#ifndef NAME_MAX
  #define NAME_MAX FILENAME_MAX
#endif

typedef enum
{
  ACTION_EXTRACT,
  ACTION_LIST_COMPONENTS,
  ACTION_LIST_FILE_GROUPS,
  ACTION_LIST_FILES,
  ACTION_TEST
} ACTION;

typedef enum
{
  FORMAT_AUTO,
  FORMAT_NEW,
  FORMAT_OLD,
  FORMAT_RAW
} FORMAT;

#define DEFAULT_OUTPUT_DIRECTORY  "."

static const char* output_directory   = DEFAULT_OUTPUT_DIRECTORY;
static const char* file_group_name    = NULL;
static const char* component_name     = NULL;
static bool junk_paths                = false;
static bool make_lowercase            = false;
static bool raw_filename              = false;
static bool use_dates                 = false;
static ACTION action                  = ACTION_EXTRACT;
static int log_level                  = UNSHIELD_LOG_LEVEL_LOWEST;
static int exit_status                = 0;
static FORMAT format                  = FORMAT_AUTO;
static int is_version                 = -1;
static const char* cab_file_name      = NULL;
static char* const* path_names        = NULL;
static int path_name_count            = 0;
static int tested_file_count          = 0;
static const char* encoding           = NULL;

static bool make_sure_directory_exists(const char* directory)/*{{{*/
{
	struct stat dir_stat;
  const char* p = directory;
  bool success = false;
  char* current = NULL;

  while (p && *p)
  {
    if ('/' == *p)
      p++;
    else if (0 == strncmp(p, "./", 2))
      p+=2;
    else if (0 == strncmp(p, "../", 3))
      p+=3;
#ifdef WIN32
    if ('\\' == *p)
      p++;
    else if (0 == strncmp(p, ".\\", 2))
      p += 2;
    else if (0 == strncmp(p, "..\\", 3))
      p += 3;
#endif
    else
    {
      int is_win_root = 0;
      const char* slash = strchr(p, '/');
#ifdef WIN32
      const char* backslash = strchr(p, '\\');
      if (NULL != backslash && (NULL == slash || backslash < slash))
        slash = backslash;
#endif

      current = strdup(directory);
      
      if (slash)
        current[slash-directory] = '\0';

#ifdef WIN32
      if (slash - directory == 2 && current[1] == ':')
        is_win_root = 1;
#endif

      if (!is_win_root && stat(current, &dir_stat) < 0)
      {
        #if defined (__MINGW32__) || defined (_WIN32)
        if (_mkdir(current) < 0)
        #else
        if (mkdir(current, 0700) < 0)
        #endif
        {
          fprintf(stderr, "Failed to create directory %s\n", directory);
          if(strlen(directory)>NAME_MAX)
            fprintf(stderr, "Directory name must be less than %i characters\n", NAME_MAX+1);
          goto exit;
        }
      }

      p = slash;
      FREE(current);
    }
  }

  success = true;

exit:
  FREE(current);
  return success;
}/*}}}*/

static void show_usage(const char* name)
{
  fprintf(stderr,
      "Syntax:\n"
      "\n"
      "\t%s [-c COMPONENT] [-d DIRECTORY] [-D LEVEL] [-g GROUP] [-h] [-i VERSION] [-e ENCODING] [-j] [-L] [-O] [-r] [-R] [-t] [-V] c|g|l|t|x CABFILE [FILENAME...]\n"
      "\n"
      "Options:\n"
      "\t-c COMPONENT  Only list/extract this component\n"
      "\t-d DIRECTORY  Extract files to DIRECTORY\n"
      "\t-D LEVEL      Set debug log level\n"
      "\t                0 - No logging (default)\n"
      "\t                1 - Errors only\n"
      "\t                2 - Errors and warnings\n"
      "\t                3 - Errors, warnings and debug messages\n"
      "\t-g GROUP      Only list/extract this file group\n"
      "\t-h            Show this help message\n"
      "\t-i VERSION    Force InstallShield version number (don't autodetect)\n"
      "\t-e ENCODING   Encoding of the names in the cabinet. By default, this depends on\n"
      "\t                the languages of the installer. Common encodings:\n"
      "\t                CP1252 - Western European\n"
      "\t                CP1250 - Central European\n"
      "\t                CP1251 - Cyrillic\n"
      "\t                CP932  - Japanese\n"
      "\t                CP949  - Korean\n"
      "\t                CP936  - Chinese (Simplified)\n"
      "\t                CP950  - Chinese (Traditional)\n"
      "\t-j            Junk paths (do not make directories)\n"
      "\t-L            Make file and directory names lowercase\n"
      "\t-O            Use old compression (normally detected automatically)\n"
      "\t-r            Save raw data (do not decompress)\n"
      "\t-R            Don't change file and directory names\n"
      "\t-t            Set the date and time of extracted files, and show them when listing files\n"
      "\t-V --version  Print copyright and version information\n"
      "\n"
      "Commands:\n"
      "\tc             List components\n"         
      "\tg             List file groups\n"         
      "\tl             List files\n"
      "\tt             Test files\n"
      "\tx             Extract files\n"
      "\n"
      "Other:\n"
      "\tCABFILE       The file to list or extract contents of. Can also be\n"
      "\t                a single-file installer (setup.exe) with a cabinet in it\n"
      "\tFILENAME...   Optionally specify names of specific files to list, test or extract"
#if HAVE_FNMATCH
      " (wildcards are supported)"
#endif
      "\n"
      ,
      name);
}

static bool handle_parameters(
    int argc, 
    char* const argv[])
{
    int c;

    static struct option long_options[] =
    {
       { "version", no_argument, NULL, 'V' },
       { NULL, 0, NULL, 0 }
    };

    while ((c = getopt_long(argc, argv, "c:d:D:g:hi:e:jLOrRtV", long_options, NULL)) != -1)
    {
    switch (c)
    {
      case 'c':
        component_name = optarg;
        break;

      case 'd':
        output_directory = optarg;
        break;

      case 'D':
        log_level = atoi(optarg);
        break;

      case 'g':
        file_group_name = optarg;
        break;

      case 'i':
        is_version = atoi(optarg);
        break;

      case 'e':
        encoding = optarg;
        break;

      case 'j':
        junk_paths = true;
        break;

      case 'L':
        make_lowercase = true;
        break;
        
      case 'R':
        raw_filename = true;
        break;

      case 'O':
        format = FORMAT_OLD;
        break;
        
      case 'r':
        format = FORMAT_RAW;
        break;

      case 't':
        use_dates = true;
        break;

      case 'V':
        printf("Unshield version " VERSION ". MIT License. (C) 2003-2023 David Eriksson.\n");
        exit(0);
        break;

      case 'h':
      default:
        show_usage(argv[0]);
        return false;
    }
	}

	unshield_set_log_level(log_level);

  if (optind == argc || !argv[optind])
  {
    fprintf(stderr, "No action provided on command line.\n\n");
    show_usage(argv[0]);
    return false;
  }

  char action_char = argv[optind++][0];
  switch (action_char)
  {
    case 'c':
      action = ACTION_LIST_COMPONENTS;
      break;

    case 'g':
      action = ACTION_LIST_FILE_GROUPS;
      break;

    case 'l':
      action = ACTION_LIST_FILES;
      break;

    case 't':
      action = ACTION_TEST;
      break;

    case 'x':
      action = ACTION_EXTRACT;
      break;

    default:
      fprintf(stderr, "Unknown action '%c' on command line.\n\n", action_char);
      show_usage(argv[0]);
      return false;
  }

  cab_file_name = argv[optind++];

  if (cab_file_name == NULL)
  {
    fprintf(stderr, "No InstallShield Cabinet File name provided on command line.\n\n");
    show_usage(argv[0]);
    return false;
  }

  path_name_count = argc - optind;
  path_names = &argv[optind];

	return true;
}

/** Check if a name in a path means the parent directory */
static bool is_parent_directory(const char* name, size_t length)
{
  if (length < 2 || name[0] != '.' || name[1] != '.')
    return false;

#ifdef _WIN32
  /* Windows ignores dots and spaces at the end of a name */
  return strspn(name, ". ") >= length;
#else
  return length == 2;
#endif
}

/** Check that a path does not lead out of the directory that it is relative to */
static bool is_path_safe(const char* path)
{
  int depth = 0;

  while (*path)
  {
    size_t length = strcspn(path, "/\\");

    if (is_parent_directory(path, length))
    {
      if (--depth < 0)
        return false;
    }
    else if (length > 1 || (length == 1 && path[0] != '.'))
    {
#ifdef _WIN32
      if (strspn(path, ". ") < length)
#endif
        depth++;
    }

    path += length;
    if (*path)
      path++;
  }

  return true;
}

/** relative is the part of the path that comes from the cabinet */
static bool check_path(const char* path, const char* relative)
{
  if (is_path_safe(relative))
    return true;

  fprintf(stderr, "\n\nExtraction failed.\n");
  fprintf(stderr, "Possible directory traversal attack for: %s\n\n", path);
  return false;
}

#ifndef _WIN32
/** Both are absolute paths, as returned by realpath() */
static bool is_inside_directory(const char* path, const char* directory)
{
  size_t length = strlen(directory);

  if (length > 0 && directory[length - 1] == '/') /* the root directory */
    length--;

  return strncmp(path, directory, length) == 0 && (path[length] == '/' || path[length] == '\0');
}

/** Like realpath() for the longest part of the path that exists */
static char* real_existing_path(const char* path)
{
  char* existing = strdup(path);
  char* result = NULL;

  while (existing && !(result = realpath(existing, NULL)) && errno == ENOENT)
  {
    char* slash = strrchr(existing, '/');
    if (!slash)
      break;
    *slash = '\0';
  }

  FREE(existing);
  return result;
}
#endif

/** Check that links do not lead out of the output directory. If a part of the path does
    not exist, the parts before it are checked. A link to something that does not exist is
    not followed when files and folders are created. */
static bool check_real_path(const char* path)
{
#ifndef _WIN32
  bool success = false;
  char* real_path = NULL;
  char* real_output_directory;

  make_sure_directory_exists(output_directory);
  real_output_directory = realpath(output_directory, NULL);
  if (real_output_directory)
    real_path = real_existing_path(path);

  if (!real_path)
    fprintf(stderr, "Failed to check the path '%s': %s\n", path, strerror(errno));
  else if (!is_inside_directory(real_path, real_output_directory))
  {
    fprintf(stderr, "\n\nExtraction failed.\n");
    fprintf(stderr, "Possible directory traversal attack for: %s\n", path);
    fprintf(stderr, "To be placed at: %s\n\n", real_path);
  }
  else
    success = true;

  FREE(real_path);
  FREE(real_output_directory);
  return success;
#else
  (void)path;
  return true;
#endif
}

/** Creates an empty file with a new name in a directory. The name is short,
    because the names of the extracted files can be as long as possible.
    mode is what it should have when it is complete, or -1 for no change. */
static bool create_temporary_file(const char* dirname, char* filename, size_t size, int* mode)
{
  unsigned i;

  *mode = -1;
  for (i = 0; i < 1000; i++)
  {
    int fd;
    int length = snprintf(filename, size, "%s.unshield%u.tmp", dirname, i);

    if (length < 0 || (size_t)length >= size)
    {
      errno = ENAMETOOLONG;
      break;
    }

#ifdef _WIN32
    fd = _open(filename, _O_CREAT | _O_EXCL | _O_WRONLY | _O_BINARY, _S_IREAD | _S_IWRITE);
    if (fd >= 0)
      _close(fd);
#else
    fd = open(filename, O_CREAT | O_EXCL | O_WRONLY, 0666);
    if (fd >= 0)
    {
      /* The umask can make it read-only, but it is opened again to write to it. */
      struct stat info;
      if (fstat(fd, &info) == 0 && !(info.st_mode & S_IWUSR) &&
          fchmod(fd, (info.st_mode & 0777) | S_IWUSR) == 0)
        *mode = info.st_mode & 0777;
      close(fd);
    }
#endif
    if (fd >= 0)
      return true;

    if (errno != EEXIST)
      break;
  }

  fprintf(stderr, "Failed to create temporary file '%s': %s\n", filename, strerror(errno));
  return false;
}

/** Both files are in the same directory, so the data is never moved */
static bool replace_file(const char* source, const char* target)
{
#ifdef _WIN32
  if (MoveFileExA(source, target, MOVEFILE_REPLACE_EXISTING))
    return true;
  fprintf(stderr, "Failed to rename '%s' to '%s': error %lu\n", source, target, (unsigned long)GetLastError());
#else
  if (rename(source, target) == 0)
    return true;
  fprintf(stderr, "Failed to rename '%s' to '%s': %s\n", source, target, strerror(errno));
#endif
  return false;
}

/** Add a file group or directory from the cabinet, and a slash */
static bool append_directory(char* path, size_t size, const char* name)
{
  size_t length;

  if (!append_name(path, size, name, make_lowercase))
    return false;

  length = strlen(path);
  if (path[length - 1] == '/')
    return true;
  if (length + 1 >= size)
    return false;
  strcpy(path + length, "/");
  return true;
}

/** Use free() for the result */
static char* get_file_name(Unshield* unshield, int index)
{
  return name_to_utf8(unshield_file_name(unshield, index));
}

static void print_extract_error(Unshield* unshield, int index)
{
  char* name = get_file_name(unshield, index);
  fprintf(stderr, "Failed to extract file '%s'.%s\n", name ? name : "",
      (log_level < 3) ? "Run unshield again with -D 3 for more information." : "");
  free(name);
}

/** Failures are only warnings, because the file itself is extracted */
static void set_file_date(Unshield* unshield, int index, const char* filename)
{
  struct tm date;
  struct utimbuf times;
  char* name = get_file_name(unshield, index);

  if (!unshield_file_date(unshield, index, &date))
  {
    fprintf(stderr, "File '%s' has no date.\n", name ? name : "");
    goto exit;
  }

  times.actime = time(NULL);
  times.modtime = mktime(&date);
  if (times.modtime == (time_t)-1 || utime(filename, &times) != 0)
    fprintf(stderr, "Failed to set the date of file '%s'.\n", name ? name : "");

exit:
  free(name);
}

static bool extract_file(Unshield* unshield, const char* prefix, int index)
{
  bool success = false;
  bool is_temporary_created = false;
  char* temporary;
  int temporary_mode = -1;
  char* dirname;
  char* filename;
  char* relative; /* the part of filename that comes from the cabinet */
  const char* directory = junk_paths ? NULL :
    unshield_directory_name(unshield, unshield_file_directory(unshield, index));
  long int path_max;

  #ifdef PATH_MAX
    path_max = PATH_MAX;
  #else
    path_max = pathconf(prefix, _PC_PATH_MAX);
    if (path_max <= 0)
      path_max = 4096;
  #endif

  dirname = malloc(path_max);
  filename = malloc(path_max);
  temporary = malloc(path_max);
  if (dirname == NULL || filename == NULL || temporary == NULL)
  {
    fprintf(stderr,"Unable to allocate memory.");
    success=false;
    goto exit;
  }


  if (snprintf(filename, path_max, "%s/", output_directory) >= path_max)
  {
    fprintf(stderr, "\nOutput directory exceeds maximum path length.\n");
    goto exit;
  }
  relative = filename + strlen(filename);

  if ((prefix && prefix[0] && !append_directory(filename, path_max, prefix)) ||
      (directory && directory[0] && !append_directory(filename, path_max, directory)) ||
      !append_name(filename, path_max, unshield_file_name(unshield, index), make_lowercase))
  {
    fprintf(stderr, "\nPath exceeds maximum path length.\n");
    goto exit;
  }

  if (!check_path(filename, relative))
    goto exit;

  strcpy(dirname, filename);
  *(strrchr(dirname, '/') + 1) = '\0';

  /* Check before folders are created, and again when all parts of the path exist */
  if (!check_real_path(filename))
    goto exit;
  make_sure_directory_exists(dirname);
  if (!check_real_path(filename))
    goto exit;

  printf("  extracting: %s\n", filename);

  /* Do not touch an existing file until the new one is complete. */
  is_temporary_created = create_temporary_file(dirname, temporary, path_max, &temporary_mode);
  if (!is_temporary_created)
    goto exit;

  switch (format)
  {
    case FORMAT_AUTO: /* already resolved */
    case FORMAT_NEW:
      success = unshield_file_save(unshield, index, temporary);
      break;
    case FORMAT_OLD:
      success = unshield_file_save_old(unshield, index, temporary);
      break;
    case FORMAT_RAW:
      success = unshield_file_save_raw(unshield, index, temporary);
      break;
  }

  if (success && use_dates)
    set_file_date(unshield, index, temporary);

#ifndef _WIN32
  if (success && temporary_mode >= 0)
    chmod(temporary, (mode_t)temporary_mode);
#endif

  if (success)
    success = replace_file(temporary, filename);

  if (success && !remember_path(filename))
    fprintf(stderr, "Warning: another file with the same path was replaced: %s\n", filename);

exit:
  if (!success)
  {
    print_extract_error(unshield, index);
    if (is_temporary_created)
      unlink(temporary);
    exit_status = 1;
  }
  free(dirname);
  free(filename);
  free(temporary);
  return success;
}

static bool is_match(const char* pattern, const char* name)
{
#if HAVE_FNMATCH
  return fnmatch(pattern, name, 0) == 0;
#else
  return strcmp(pattern, name) == 0;
#endif
}

static bool should_process_file(Unshield* unshield, int index)
{
  bool result = false;
  char* name;
  int i;

  if (path_name_count == 0)
    return true;

  name = get_file_name(unshield, index);
  for (i = 0; i < path_name_count && !result; i++)
    result = is_match(path_names[i], unshield_file_name(unshield, index)) ||
      (name && is_match(path_names[i], name));
  free(name);

  return result;
}

/** Check if a file should be used, and report it if its entry in the header is damaged */
static bool is_file_usable(Unshield* unshield, int index)
{
  if (index < 0 || index >= unshield_file_count(unshield))
    return false;

  if (unshield_file_is_valid(unshield, index))
    return true;

  if (!unshield_file_name(unshield, index)) /* unused entries do have a name */
  {
    fprintf(stderr, "The header entry of file %i is damaged\n", index);
    exit_status = 1;
  }

  return false;
}

static int extract_helper(Unshield* unshield, const char* prefix, int first, int last)/*{{{*/
{
  int i;
  int count = 0;
  
  for (i = first; i <= last; i++)
  {
    if (is_file_usable(unshield, i) 
        && should_process_file(unshield, i) 
        && extract_file(unshield, prefix, i))
      count++;
  }

  return count;
}/*}}}*/

static bool test_file(Unshield* unshield, int index)
{
  bool success = false;
  char* name = get_file_name(unshield, index);

  printf("  testing: %s\n", name ? name : "");
  free(name);

    switch (format)
    {
        case FORMAT_AUTO: /* already resolved */
        case FORMAT_NEW:
            success = unshield_file_save(unshield, index, NULL);
            break;
        case FORMAT_OLD:
            success = unshield_file_save_old(unshield, index, NULL);
            break;
        case FORMAT_RAW:
            success = unshield_file_save_raw(unshield, index, NULL);
            break;
    }

  if (!success)
  {
    print_extract_error(unshield, index);
    exit_status = 1;
  }

  return success;
}

static int test_helper(Unshield* unshield, const char* prefix, int first, int last)/*{{{*/
{
  int i;
  int count = 0;
  
  for (i = first; i <= last; i++)
  {
    if (is_file_usable(unshield, i)
        && should_process_file(unshield, i)
        && test_file(unshield, i))
      count++;
  }

  tested_file_count += count;
  return count;
}/*}}}*/

/** Damage can go unnoticed without checksums, so do not let the user think that all is well */
static void warn_if_checksums_not_verified(Unshield* unshield)
{
  if (!unshield_has_checksums(unshield))
    fprintf(stderr, "Warning: This cabinet has no checksums, so some damage cannot be detected.\n");
  else if (format != FORMAT_NEW)
    fprintf(stderr, "Warning: Checksums are not verified with the %s option, so some damage cannot be detected.\n",
        format == FORMAT_RAW ? "-r" : "-O");
}

static bool list_components(Unshield* unshield)
{
  int i;
  int count = unshield_component_count(unshield);

  if (count < 0)
    return false;
  
  for (i = 0; i < count; i++)
  {
    char* name = name_to_utf8(unshield_component_name(unshield, i));
    printf("%s\n", name ? name : "");
    free(name);
  }

  printf("-------\n%i components\n", count);


  return true;
}

static bool list_file_groups(Unshield* unshield)
{
  int i;
  int count = unshield_file_group_count(unshield);

  if (count < 0)
    return false;
  
  for (i = 0; i < count; i++)
  {
    char* name = name_to_utf8(unshield_file_group_name(unshield, i));
    printf("%s\n", name ? name : "");
    free(name);
  }

  printf("-------\n%i file groups\n", count);


  return true;
}

static int list_files_helper(Unshield* unshield, const char* prefix, int first, int last)/*{{{*/
{
  int i;
  int valid_count = 0;

  for (i = first; i <= last; i++)
  {
    if (is_file_usable(unshield, i) && should_process_file(unshield, i))
    {
      bool has_prefix = prefix && prefix[0];
      char* group = name_to_utf8(prefix);
      char* directory = name_to_utf8(unshield_directory_name(unshield, unshield_file_directory(unshield, i)));
      char* file_name = get_file_name(unshield, i);
      size_t length;
      bool has_separator;
      char date[32] = "";

      valid_count++;

      if (!group || !directory || !file_name)
      {
        fprintf(stderr, "Unable to allocate memory.\n");
        exit(1);
      }

      length = strlen(directory);
      has_separator = length ? '\\' == directory[length - 1] : has_prefix;

      if (use_dates)
      {
        struct tm tm;
        if (!unshield_file_date(unshield, i, &tm) ||
            !strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S  ", &tm))
          strcpy(date, "-------------------  ");
      }

      printf(" %8" SIZE_FORMAT "  %s%s%s%s%s%s\n",
          unshield_file_size(unshield, i), date,
          group, has_prefix ? "\\" : "",
          directory, has_separator ? "" : "\\",
          file_name);
      free(group);
      free(directory);
      free(file_name);
    }
  }

  return valid_count;
}/*}}}*/

typedef int (*ActionHelper)(Unshield* unshield, const char* prefix, int first, int last);

/** The name can be as it is shown, or as it is in the cabinet */
static UnshieldFileGroup* find_file_group(Unshield* unshield, const char* name)
{
  UnshieldFileGroup* result = unshield_file_group_find(unshield, name);
  int i;

  for (i = 0; !result && i < unshield_file_group_count(unshield); i++)
  {
    char* shown = name_to_utf8(unshield_file_group_name(unshield, i));
    if (shown && strcmp(shown, name) == 0)
      result = unshield_file_group_get(unshield, i);
    free(shown);
  }

  return result;
}

static bool do_action(Unshield* unshield, ActionHelper helper)
{
  int count = 0;

  if (component_name)
  {
    fprintf(stderr, "This action is not implemented for components, sorry! Patch welcome!\n");
    return false;
  }
  else if (file_group_name)
  {
    UnshieldFileGroup* file_group = find_file_group(unshield, file_group_name);
    printf("File group: %s\n", file_group_name);
    if (file_group)
      count = helper(unshield, file_group->name, file_group->first_file, file_group->last_file);
  }
  else
  {
    int i;

    for (i = 0; i < unshield_file_group_count(unshield); i++)
    {
      UnshieldFileGroup* file_group = unshield_file_group_get(unshield, i);
      if (file_group && file_group->first_file != -1)
        count += helper(unshield, file_group->name, file_group->first_file, file_group->last_file);
    }
  }

  printf(" --------  %s-------\n          %i files\n",
      use_dates && action == ACTION_LIST_FILES ? "-------------------  " : "", count);

  return true;
}

/** Print only the first error, which is the most specific one */
static void print_first_error(void* userdata, int level, const char* file, int line, const char* format, va_list ap)
{
  bool* is_printed = userdata;
  (void)file;
  (void)line;

  if (level != UNSHIELD_LOG_LEVEL_ERROR || *is_printed)
    return;

  vfprintf(stderr, format, ap);
  fputc('\n', stderr);
  *is_printed = true;
}

/** Errors are not logged by default, so open the cabinet again to tell why it failed */
static Unshield* open_and_print_error(void)
{
  bool is_printed = false;
  Unshield* unshield;

  unshield_set_log_handler(print_first_error, &is_printed);
  unshield = unshield_open_force_version(cab_file_name, is_version);
  unshield_set_log_handler(NULL, NULL);

  return unshield;
}

#ifdef _WIN32
static UINT console_code_page;

static void restore_console(void)
{
  SetConsoleOutputCP(console_code_page);
}

/** Names are UTF-8, see unshield.manifest. The console is shared with other programs. */
static void set_up_console(void)
{
  console_code_page = GetConsoleOutputCP();
  if (console_code_page && GetACP() == CP_UTF8 && SetConsoleOutputCP(CP_UTF8))
    atexit(restore_console);
}
#endif

int main(int argc, char* const argv[])
{
  bool success = false;
  Unshield* unshield = NULL;

  setlocale(LC_ALL, "");
#ifdef _WIN32
  if (GetACP() == CP_UTF8)
    setlocale(LC_ALL, ".UTF-8"); /* not supported by old runtime libraries */
  set_up_console();
#endif

  if (!handle_parameters(argc, argv))
    goto exit;

  unshield = unshield_open_force_version(cab_file_name, is_version);
  if (!unshield && log_level < UNSHIELD_LOG_LEVEL_ERROR)
    unshield = open_and_print_error();
  if (!unshield)
  {
    fprintf(stderr, "Failed to open %s as an InstallShield Cabinet File\n", cab_file_name);
    goto exit;
  }

  if (!names_open(unshield, encoding, raw_filename))
  {
    fprintf(stderr, "Cannot use encoding '%s'\n", encoding);
    goto exit;
  }

  if (format == FORMAT_AUTO && (action == ACTION_EXTRACT || action == ACTION_TEST))
    format = unshield_is_old_compression(unshield) ? FORMAT_OLD : FORMAT_NEW;

  printf("Cabinet: %s\n", cab_file_name);

  switch (action)
  {
    case ACTION_EXTRACT:
      success = do_action(unshield, extract_helper);
      break;

    case ACTION_LIST_COMPONENTS:
      success = list_components(unshield);
      break;

    case ACTION_LIST_FILE_GROUPS:
      success = list_file_groups(unshield);
      break;

    case ACTION_LIST_FILES:
      success = do_action(unshield, list_files_helper);
      break;
      
    case ACTION_TEST:
      if (strcmp(output_directory, DEFAULT_OUTPUT_DIRECTORY) != 0)
        fprintf(stderr, "Output directory (-d) option has no effect with test (t) command.\n");
      if (make_lowercase)
        fprintf(stderr, "Make lowercase (-L) option has no effect with test (t) command.\n");
      success = do_action(unshield, test_helper);
      if (success && exit_status == 0 && tested_file_count > 0)
        warn_if_checksums_not_verified(unshield);
      break;
  }

exit:
  unshield_close(unshield);
  names_close();
  if (!success)
    exit_status = 1;
  return exit_status;
}

