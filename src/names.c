#include "names.h"
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef HAVE_CONFIG_H
#include "lib/unshield_config.h"
#endif
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(HAVE_ICONV)
#include <iconv.h>
#endif

#define CP_WESTERN 1252

/* A character can become up to 4 bytes in UTF-8, and other bytes become a code such as %83 */
#define MAX_EXPANSION 4

typedef struct
{
  unsigned code_page;
  const char* language; /* in English, as in the names of file groups */
} Language;

/* Names can continue, for example "Chinese (Taiwan)". The first match is used. */
static const Language LANGUAGES[] =
{
  { 932, "Japanese" }, { 949, "Korean" },
  { 936, "Chinese (Simplified)" }, { 936, "Chinese (PRC)" }, { 936, "Chinese (Singapore)" },
  { 950, "Chinese" }, { 874, "Thai" }, { 1258, "Vietnamese" },
  { 1250, "Albanian" }, { 1250, "Croatian" }, { 1250, "Czech" }, { 1250, "Hungarian" },
  { 1250, "Polish" }, { 1250, "Romanian" }, { 1250, "Serbian (Latin)" }, { 1250, "Slovak" },
  { 1250, "Slovenian" },
  { 1251, "Belarusian" }, { 1251, "Bulgarian" }, { 1251, "Macedonian" }, { 1251, "Russian" },
  { 1251, "Serbian" }, { 1251, "Ukrainian" },
  { 1253, "Greek" }, { 1254, "Turkish" }, { 1255, "Hebrew" }, { 1256, "Arabic" }, { 1256, "Farsi" },
  { 1257, "Estonian" }, { 1257, "Latvian" }, { 1257, "Lithuanian" },
  { CP_WESTERN, "Basque" }, { CP_WESTERN, "Catalan" }, { CP_WESTERN, "Danish" },
  { CP_WESTERN, "Dutch" }, { CP_WESTERN, "Finnish" }, { CP_WESTERN, "French" },
  { CP_WESTERN, "German" }, { CP_WESTERN, "Icelandic" }, { CP_WESTERN, "Indonesian" },
  { CP_WESTERN, "Italian" }, { CP_WESTERN, "Norwegian" }, { CP_WESTERN, "Portuguese" },
  { CP_WESTERN, "Spanish" }, { CP_WESTERN, "Swedish" }
};

/* The lowest 10 bits of a Windows language identifier, for languages that are not Western */
static const struct { uint16_t id; uint16_t code_page; } LANGUAGE_IDS[] =
{
  { 0x01, 1256 }, { 0x02, 1251 }, { 0x05, 1250 }, { 0x08, 1253 }, { 0x0d, 1255 }, { 0x0e, 1250 },
  { 0x11, 932 }, { 0x12, 949 }, { 0x15, 1250 }, { 0x18, 1250 }, { 0x19, 1251 }, { 0x1a, 1250 },
  { 0x1b, 1250 }, { 0x1c, 1250 }, { 0x1e, 874 }, { 0x1f, 1254 }, { 0x20, 1256 }, { 0x22, 1251 },
  { 0x23, 1251 }, { 0x24, 1250 }, { 0x25, 1257 }, { 0x26, 1257 }, { 0x27, 1257 }, { 0x29, 1256 },
  { 0x2a, 1258 }, { 0x2f, 1251 }
};

static bool is_raw_name        = false;
static bool is_unicode_name    = false; /* already UTF-8 */
static bool is_encoding_open   = false;
static bool is_encoding_chosen = false; /* by us, so tell the user */
static bool is_hint_printed    = false;
static char encoding_name[16];

static bool starts_with(const char* text, const char* prefix)
{
  return strncmp(text, prefix, strlen(prefix)) == 0;
}

static unsigned code_page_from_id(unsigned id)
{
  size_t i;

  if ((id & 0x3ff) == 0x09) /* English */
    return 0;
  if (id == 0x0404 || id == 0x0c04 || id == 0x1404) /* Taiwan, Hong Kong and Macao */
    return 950;
  if ((id & 0x3ff) == 0x04)
    return 936;
  if (id == 0x0c1a) /* Serbian (Cyrillic) */
    return 1251;

  for (i = 0; i < sizeof(LANGUAGE_IDS) / sizeof(LANGUAGE_IDS[0]); i++)
    if (LANGUAGE_IDS[i].id == (id & 0x3ff))
      return LANGUAGE_IDS[i].code_page;

  return CP_WESTERN;
}

/** The code page for a file group, or 0 if it does not tell. From version 6, there are
    groups for each language of the installer, with names such as
    "<Support>Japanese String Tables" and "<Support>0x0411 Files". */
static unsigned code_page_from_group(const char* name)
{
  static const char PREFIX[] = "<Support>";
  size_t i;

  if (!name || !starts_with(name, PREFIX))
    return 0;
  name += strlen(PREFIX);

  if (starts_with(name, "0x"))
  {
    char* end;
    unsigned long id = strtoul(name, &end, 16);
    return *end == ' ' && id > 0 && id <= 0xffff ? code_page_from_id((unsigned)id) : 0;
  }

  for (i = 0; i < sizeof(LANGUAGES) / sizeof(LANGUAGES[0]); i++)
    if (starts_with(name, LANGUAGES[i].language) && name[strlen(LANGUAGES[i].language)] == ' ')
      return LANGUAGES[i].code_page;

  return 0; /* also for English, which does not need any special characters */
}

/** Returns 0 if the languages of the installer use different code pages */
static unsigned select_code_page(Unshield* unshield)
{
  unsigned result = 0;
  int i;

  for (i = 0; i < unshield_file_group_count(unshield); i++)
  {
    unsigned code_page = code_page_from_group(unshield_file_group_name(unshield, i));
    if (result && code_page && code_page != result)
      return 0;
    if (code_page)
      result = code_page;
  }

  return result ? result : CP_WESTERN;
}

#ifdef _WIN32

static UINT code_page;

static bool open_encoding(const char* name)
{
  /* Other names than CP and a number, for the most common encodings */
  static const struct { const char* name; UINT code_page; } NAMES[] =
  {
    { "SHIFT_JIS", 932 }, { "SHIFT-JIS", 932 }, { "SJIS", 932 }, { "GB2312", 936 }, { "GBK", 936 },
    { "EUC-KR", 949 }, { "BIG5", 950 }, { "UTF-8", CP_UTF8 }
  };
  size_t i;

  code_page = 0;
  if (_strnicmp(name, "CP", 2) == 0 && isdigit((unsigned char)name[2]))
  {
    char* end;
    unsigned long number = strtoul(name + 2, &end, 10);
    if (!*end)
      code_page = (UINT)number;
  }

  for (i = 0; i < sizeof(NAMES) / sizeof(NAMES[0]); i++)
    if (_stricmp(name, NAMES[i].name) == 0)
      code_page = NAMES[i].code_page;

  is_encoding_open = code_page != 0 && IsValidCodePage(code_page);
  return is_encoding_open;
}

void names_close(void)
{
  is_encoding_open = false;
}

/** Decode one character. Returns how many bytes it has, or 0 if it is not valid. */
static size_t decode(const char* input, size_t size, char** output)
{
  WCHAR wide[2];
  int length, count;

  for (length = 1; length <= 4 && (size_t)length <= size; length++)
  {
    if (length == 1 && IsDBCSLeadByteEx(code_page, (BYTE)input[0]))
      continue;
    count = MultiByteToWideChar(code_page, MB_ERR_INVALID_CHARS, input, length, wide, 2);
    if (count > 0)
    {
      *output += WideCharToMultiByte(CP_UTF8, 0, wide, count, *output, MAX_EXPANSION, NULL, NULL);
      return (size_t)length;
    }
  }

  return 0;
}

#elif defined(HAVE_ICONV)

static iconv_t descriptor = (iconv_t)-1;
/* What a backslash becomes, which is a yen sign in SHIFT_JIS */
static char backslash[MAX_EXPANSION + 1];

/** Decode as much as possible. Returns how many bytes that is, and the next one is not valid. */
static size_t decode(const char* input, size_t size, char** output)
{
  char* from = (char*)input;
  size_t from_left = size;
  size_t to_left = from_left * MAX_EXPANSION;
  size_t length = strlen(backslash);
  char* p = *output;

  iconv(descriptor, NULL, NULL, NULL, NULL);
  iconv(descriptor, &from, &from_left, output, &to_left);

  if (length > 1)
  {
    char* end = *output;
    char* to = p;
    while (p < end)
    {
      if ((size_t)(end - p) >= length && memcmp(p, backslash, length) == 0)
        *to++ = '\\', p += length;
      else
        *to++ = *p++;
    }
    *output = to;
  }

  return (size_t)(from - input);
}

static bool open_encoding(const char* name)
{
  char* end = backslash;

  descriptor = iconv_open("UTF-8", name);
  if (descriptor == (iconv_t)-1)
    return false;

  decode("\\", 1, &end);
  *end = '\0';
  is_encoding_open = true;
  return true;
}

void names_close(void)
{
  if (descriptor != (iconv_t)-1)
    iconv_close(descriptor);
  descriptor = (iconv_t)-1;
  is_encoding_open = false;
}

#else

static bool open_encoding(const char* name)
{
  (void)name;
  return false;
}

void names_close(void)
{
}

static size_t decode(const char* input, size_t size, char** output)
{
  (void)input;
  (void)size;
  (void)output;
  return 0;
}

#endif

bool names_open(Unshield* unshield, const char* encoding, bool is_raw)
{
  unsigned selected;

  is_raw_name = is_raw;
  is_unicode_name = unshield_is_unicode(unshield);
  if (encoding && !is_unicode_name)
    return open_encoding(encoding);

  if (is_raw || is_unicode_name)
    return true;

  is_encoding_chosen = true;
  selected = select_code_page(unshield);
  if (selected)
  {
    snprintf(encoding_name, sizeof(encoding_name), "CP%u", selected);
    open_encoding(encoding_name); /* if it is not available, the encoding is not known */
  }
  return true;
}

static void print_hint(void)
{
  if (!is_encoding_chosen || is_hint_printed)
    return;

  is_hint_printed = true;
  if (!is_encoding_open)
    fprintf(stderr, "Some names have characters in an unknown encoding. Use -e to read them, see -h.\n");
  else
    fprintf(stderr, "Names are read as %s. If they are wrong, use -e with another encoding, see -h.\n", encoding_name);
}

/** Convert to UTF-8. Use free() for the result. */
static char* decode_name(const char* name)
{
  size_t length = strlen(name);
  const char* end = name + length;
  char* result;
  char* output;
  const char* p;

  if (length > SIZE_MAX / 16) /* leave room for more characters in name_to_utf8() */
    return NULL;
  result = malloc(length * MAX_EXPANSION + 1);
  if (!result)
    return NULL;
  output = result;

  for (p = name; *p && !(*p & 0x80); p++)
    ;
  if (!*p || is_unicode_name || (is_raw_name && !is_encoding_open))
    return strcpy(result, name);

  print_hint();
  while (name < end)
  {
    size_t used = 0;

    if (is_encoding_open)
      used = decode(name, (size_t)(end - name), &output);
    else if (!(*name & 0x80))
      *output++ = *name, used = 1;

    name += used;
    if (used == 0) /* different names must stay different */
      output += sprintf(output, "%%%02X", (unsigned char)*name++);
  }
  *output = '\0';

  return result;
}

/** Copy a UTF-8 name, without control characters. In a path, also replace characters that
    cannot be in file names on all systems. Returns false if the output is too small. */
static bool clean_name(const char* name, char* output, size_t size, bool is_path, bool make_lowercase)
{
  char* start = output; /* of this part of the path */
  const char* end = output + size;

  for (;; name++)
  {
    unsigned char c = (unsigned char)*name;
    bool is_control = c < 0x20 || c == 0x7f;

    if (is_path && (c == '/' || c == '\\'))
      c = '/';

    if (is_path && (c == '/' || c == '\0') && !is_raw_name)
    {
      /* Windows removes spaces and dots at the end of a name. Keep "." and "..",
         they are checked later. */
      size_t length = (size_t)(output - start);
      if (length > 0 && (output[-1] == ' ' || output[-1] == '.') &&
          !(length == 1 && start[0] == '.') && !(length == 2 && start[0] == '.' && start[1] == '.'))
        output[-1] = '_';
    }

    if (c == '\0')
      break;

    if (is_raw_name)
      is_control = false;
    else if (c == 0xc2 && (unsigned char)name[1] >= 0x80 && (unsigned char)name[1] < 0xa0)
    {
      is_control = true; /* U+0080 to U+009F */
      c = (unsigned char)*++name;
    }

    if (end - output <= (is_control ? 3 : 1))
      return false;

    if (is_raw_name)
      *output++ = (char)c;
    else if (is_control)
      output += sprintf(output, "%%%02X", c);
    else if (is_path && strchr("<>:\"|?*", c))
      *output++ = '_';
    else
      *output++ = make_lowercase && c < 0x80 ? (char)tolower(c) : (char)c;

    if (is_path && c == '/')
      start = output;
  }

  *output = '\0';
  return true;
}

char* name_to_utf8(const char* name)
{
  char* decoded = decode_name(name ? name : "");
  size_t size = decoded ? strlen(decoded) * 3 + 4 : 0;
  char* result = decoded ? malloc(size) : NULL;

  if (result)
    clean_name(decoded, result, size, false, false);
  free(decoded);
  return result;
}

bool append_name(char* path, size_t size, const char* name, bool make_lowercase)
{
  size_t length = strlen(path);
  char* decoded = decode_name(name);
  bool success = decoded && clean_name(decoded, path + length, size - length, true, make_lowercase);

  free(decoded);
  return success;
}

typedef struct Path
{
  struct Path* next;
  char text[];
} Path;

/* Upper and lower case are the same on most systems */
static int fold(char c)
{
#if defined(_WIN32) || defined(__APPLE__)
  return tolower((unsigned char)c);
#else
  return (unsigned char)c;
#endif
}

static bool is_same_path(const char* a, const char* b)
{
  while (*a && fold(*a) == fold(*b))
    a++, b++;
  return !*a && !*b;
}

bool remember_path(const char* path)
{
  static Path* table[1 << 14]; /* used until the program ends */
  uint32_t hash = 2166136261u;
  const char* p;
  Path* item;
  Path** slot;

  for (p = path; *p; p++)
    hash = (hash ^ (uint32_t)fold(*p)) * 16777619u;
  slot = &table[(hash ^ hash >> 16) % (sizeof(table) / sizeof(table[0]))];

  for (item = *slot; item; item = item->next)
    if (is_same_path(item->text, path))
      return false;

  item = malloc(sizeof(Path) + strlen(path) + 1);
  if (item)
  {
    strcpy(item->text, path);
    item->next = *slot;
    *slot = item;
  }
  return true;
}
