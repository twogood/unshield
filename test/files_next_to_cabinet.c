/* InstallShield 5: files that are stored next to the cabinet, not inside it */
#include <libunshield.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#ifndef _WIN32
#include <dirent.h>
#endif

/* Keep checks active in Release builds too. */
#define CHECK(condition) do { if (!(condition)) { \
  fprintf(stderr, "Line %d: %s\n", __LINE__, #condition); \
  exit(EXIT_FAILURE); } } while (0)

enum
{
  DESCRIPTOR = 20,     /* from the start of the header */
  LIST       = 0x280,  /* these are from the descriptor */
  GROUP      = 0x290,
  FOLDER     = 0x2f0,
  FILE_TABLE = 0x320,
  DIRECTORY  = 16,     /* these are from the file table */
  NAME       = 32,
  ENTRY      = 48,
  SOURCE     = 112,
  SIZE       = DESCRIPTOR + FILE_TABLE + SOURCE + 48,
  LENGTH     = 1000
};

static const char* const IN_FOLDER = "cabinet/DISC/Sub/dir/FILE.TXT";
static const char* const NO_FOLDER = "cabinet/dir/file.txt";
static const char* const OUTSIDE = "file.txt";
static uint8_t content[LENGTH + 1];

static uint8_t volume_info;  /* 0x20: the files are next to the cabinet */
static uint32_t compressed_size = LENGTH;
static bool is_count_wrong;  /* the count of source folders does not agree with the file table */
static uint32_t data_offset; /* SIZE is where the cabinet ends */
static const char* source_folder;  /* from the root of the disc, or NULL */
static bool is_missing_reported;
static bool is_cut_off_reported;
static bool is_wrong_size_reported;
static bool is_early_end_reported;

static void log_handler(void* userdata, int level, const char* file, int line, const char* format, va_list ap)
{
  char message[500];

  (void)userdata; (void)file; (void)line;
  if (level != UNSHIELD_LOG_LEVEL_ERROR)
    return;

  vsnprintf(message, sizeof(message), format, ap);
  fprintf(stderr, "%s\n", message);
  if (strstr(message, "The files of this cabinet are next to it, but file 0 (file.txt) was not found there"))
    is_missing_reported = true;
  if (strstr(message, "The cabinet ends before file 0 (file.txt), so it is probably cut off"))
    is_cut_off_reported = true;
  if (strstr(message, "File 0 (file.txt) next to the cabinet has"))
    is_wrong_size_reported = true;
  if (strstr(message, "File 0 (file.txt) next to the cabinet ends too early"))
    is_early_end_reported = true;
}

static void put32(uint8_t* p, uint32_t value)
{
  for (unsigned i = 0; i < 4; ++i)
    p[i] = (uint8_t)(value >> (8 * i));
}

/* Changes the content so that it is as long when it is compressed, and compresses it. */
static void compress_to_same_size(uint8_t* compressed)
{
  static uint8_t buffer[2 * LENGTH];
  uint32_t random = 1;

  for (unsigned attempt = 0; attempt < 10 * LENGTH; ++attempt)
  {
    z_stream stream;

    for (unsigned i = 0; i < LENGTH; ++i)
    {
      random = random * 1103515245u + 12345u;
      content[i] = i < attempt % LENGTH ? 0 : (uint8_t)(random >> 16);
    }

    memset(&stream, 0, sizeof(stream));
    CHECK(deflateInit2(&stream, Z_BEST_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) == Z_OK);
    stream.next_in = content;
    stream.avail_in = LENGTH;
    stream.next_out = buffer;
    stream.avail_out = sizeof(buffer);
    CHECK(deflate(&stream, Z_SYNC_FLUSH) == Z_OK);
    CHECK(stream.avail_in == 0);
    deflateEnd(&stream);

    if (stream.total_out == LENGTH)
    {
      memcpy(compressed, buffer, LENGTH);
      return;
    }
  }
  CHECK(!"no content found that has the same size when it is compressed");
}

#ifndef _WIN32
/* Callbacks with files that are not a FILE*, as a user of the library can have */
typedef struct { uint32_t magic; FILE* file; bool is_output; } MyFile;
enum { MAGIC = 0x4d79466c };
static int open_files;
static bool is_output_full;

static FILE* get_file(void* file)
{
  CHECK(((MyFile*)file)->magic == MAGIC);
  return ((MyFile*)file)->file;
}

static void* my_fopen(const char* filename, const char* modes, void* userdata)
{
  FILE* file = fopen(filename, modes);
  MyFile* result;
  (void)userdata;
  if (!file)
    return NULL;
  result = malloc(sizeof(MyFile));
  CHECK(result != NULL);
  result->magic = MAGIC;
  result->file = file;
  result->is_output = modes[0] == 'w';
  ++open_files;
  return result;
}

static int my_fclose(void* file, void* userdata)
{
  int result = fclose(get_file(file));
  (void)userdata;
  if (is_output_full && ((MyFile*)file)->is_output)
    result = EOF;
  free(file);
  --open_files;
  return result;
}

static int my_fseek(void* file, long offset, int whence, void* userdata) { (void)userdata; return fseek(get_file(file), offset, whence); }
static long my_ftell(void* file, void* userdata) { (void)userdata; return ftell(get_file(file)); }
static size_t my_fread(void* p, size_t size, size_t n, void* file, void* userdata) { (void)userdata; return fread(p, size, n, get_file(file)); }
static size_t my_fwrite(const void* p, size_t size, size_t n, void* file, void* userdata) { (void)userdata; return fwrite(p, size, n, get_file(file)); }
static void* my_opendir(const char* name, void* userdata) { (void)userdata; return opendir(name); }
static int my_closedir(void* dir, void* userdata) { (void)userdata; return closedir(dir); }
static struct dirent* my_readdir(void* dir, void* userdata) { (void)userdata; return readdir(dir); }

static const UnshieldIoCallbacks callbacks = { my_fopen, my_fseek, my_ftell, my_fread, my_fwrite,
  my_fclose, my_opendir, my_closedir, my_readdir };
#endif

static void write_file(const char* name, const void* data, size_t size)
{
  FILE* file = fopen(name, "wb");
  CHECK(file != NULL);
  CHECK(fwrite(data, 1, size, file) == size);
  CHECK(fclose(file) == 0);
}

static bool save(const char* folder, const char* directory, uint8_t flags)
{
  static uint8_t header[SIZE];
  static uint8_t result[LENGTH + 2];
  uint8_t* descriptor = header + DESCRIPTOR;
  uint8_t* table = descriptor + FILE_TABLE;
  uint8_t* entry = table + ENTRY;
  Unshield* unshield;
  bool success;

  memset(header, 0, sizeof(header));
  put32(header, 0x28635349);
  put32(header + 4, 0x01005201);
  header[8] = volume_info;
  put32(header + 12, DESCRIPTOR);
  put32(header + 16, SIZE - DESCRIPTOR);
  put32(descriptor + 0x0c, FILE_TABLE);
  put32(descriptor + 0x1c, 1); /* directories */
  put32(descriptor + 0x28, 1); /* files */
  put32(descriptor + 0x3e, LIST);
  put32(descriptor + LIST + 4, GROUP);
  if (folder)
  {
    put32(descriptor + GROUP + 0x58, FOLDER);
    strcpy((char*)descriptor + FOLDER, folder);
  }
  put32(table, DIRECTORY);
  put32(table + 4, ENTRY);
  if (source_folder)
  {
    /* The source folders are between the directories and the files. */
    descriptor[0x22] = 2;
    put32(descriptor + 0x2c, 3 * 4);
    put32(table + 4, NAME);
    put32(table + 8, SOURCE);
    put32(table + 12, ENTRY);
    entry[6] = 1;
    strcpy((char*)table + SOURCE, source_folder);
  }
  else if (is_count_wrong)
  {
    descriptor[0x22] = 2;
    put32(descriptor + 0x2c, 4);
  }
  strcpy((char*)table + DIRECTORY, directory);
  strcpy((char*)table + NAME, "file.txt");
  put32(entry, NAME);
  entry[8] = flags;
  put32(entry + 0x0a, LENGTH);
  put32(entry + 0x0e, compressed_size);
  put32(entry + 0x26, data_offset);
  write_file("cabinet/data1.cab", header, SIZE);

  unshield = unshield_open("cabinet/data1.cab");
  CHECK(unshield != NULL);
  if (volume_info || data_offset == SIZE)
    CHECK(unshield_is_old_compression(unshield));
  remove("output");
  is_missing_reported = is_cut_off_reported = is_wrong_size_reported = is_early_end_reported = false;
  success = unshield_file_save_old(unshield, 0, "output");
  CHECK(unshield_file_save(unshield, 0, NULL) == success);
  unshield_close(unshield);

#ifndef _WIN32
  unshield = unshield_open2("cabinet/data1.cab", &callbacks, NULL);
  CHECK(unshield != NULL);
  is_output_full = true; /* the last data cannot be written */
  CHECK(!unshield_file_save(unshield, 0, "output"));
  CHECK(!unshield_file_save_old(unshield, 0, "output"));
  is_output_full = false;
  CHECK(unshield_file_save_old(unshield, 0, "output") == success);
  unshield_close(unshield);
  CHECK(open_files == 0);
#endif

  if (success)
  {
    FILE* file = fopen("output", "rb");
    CHECK(file != NULL);
    CHECK(fread(result, 1, sizeof(result), file) == LENGTH);
    CHECK(fclose(file) == 0);
    CHECK(memcmp(result, content, LENGTH) == 0);
  }
  return success;
}

int main(void)
{
  for (unsigned i = 0; i < sizeof(content); ++i)
    content[i] = (uint8_t)(i * 7 + 1);
  remove(IN_FOLDER);
  remove(NO_FOLDER);
  write_file(OUTSIDE, content, LENGTH);

  unshield_set_log_handler(log_handler, NULL);

  /* flags: 0 is not compressed, 4 is compressed. Equal sizes mean that it is not. */
  for (unsigned i = 0; i < 8; ++i)
  {
    uint8_t flags = i & 1 ? 4 : 0;

    /* The cabinet says that its files are next to it: then the offset does not matter.
       Otherwise the file starts where the cabinet ends, or after that. */
    volume_info = i & 2 ? 0x20 : 0;
    data_offset = i & 4 ? SIZE : volume_info ? 100 : SIZE + 1000;

    CHECK(!save(NULL, "dir", flags));
    CHECK(is_missing_reported == (volume_info != 0));
    CHECK(is_cut_off_reported == (volume_info == 0));
    CHECK(!save("Disc\\sub", "dir", flags));

    /* The folder of the file group, with other upper and lower case */
    write_file(IN_FOLDER, content, LENGTH);
    CHECK(save("Disc\\sub", "dir", flags));
    CHECK(!is_missing_reported && !is_cut_off_reported);
    CHECK(save("Disc\\sub\\", "DIR", flags));
    CHECK(save("Disc", "sub\\dir", flags));
    CHECK(save(NULL, "disc\\sub\\dir", flags));
    CHECK(!save(NULL, "dir", flags));

    /* The size is wrong. */
    write_file(IN_FOLDER, content, LENGTH + 1);
    CHECK(!save("Disc\\sub", "dir", flags));
    write_file(IN_FOLDER, content, LENGTH - 100);
    CHECK(!save("Disc\\sub", "dir", flags));
    CHECK(remove(IN_FOLDER) == 0);

    /* Without the folder */
    write_file(NO_FOLDER, content, LENGTH);
    CHECK(save(NULL, "dir", flags));
    CHECK(save("missing", "dir", flags));
    CHECK(remove(NO_FOLDER) == 0);

    /* Outside the directory of the cabinet */
    CHECK(save("..", "", flags)); /* one directory up is allowed for the folder */
    CHECK(save("..\\", "", flags));
    CHECK(!save("..\\cabinet\\..", "", flags));
    CHECK(!save("..\\..", "", flags));
    CHECK(!save("..", "..", flags));
    CHECK(!save("Disc\\..\\..", "", flags));
    CHECK(!save(NULL, "..", flags));
    CHECK(!save(NULL, "dir/../..", flags));
  }

  /* A cabinet with source folders */
  volume_info = 0;
  data_offset = SIZE;
  for (uint8_t flags = 0; flags <= 4; flags += 4)
  {
    source_folder = "\\disc\\sub\\dir";
    CHECK(!save(NULL, "other", flags));
    CHECK(is_missing_reported && !is_cut_off_reported);

    write_file(IN_FOLDER, content, LENGTH);
    CHECK(save(NULL, "other", flags));
    source_folder = "\\Cabinet\\Disc\\sub\\dir";
    CHECK(save(NULL, "other", flags));
    source_folder = "\\cabinet\\missing";
    CHECK(!save(NULL, "other", flags));
    source_folder = "\\cabinet\\..";
    CHECK(!save(NULL, "other", flags));

    source_folder = NULL;
    is_count_wrong = true;
    CHECK(save("Disc\\sub", "dir", flags));
    is_count_wrong = false;
    CHECK(remove(IN_FOLDER) == 0);
  }

  /* Really compressed, also when there is more data after it. */
  {
    static uint8_t compressed[LENGTH + 100];
    compress_to_same_size(compressed);
    write_file(NO_FOLDER, compressed, LENGTH);
    CHECK(save(NULL, "dir", 4));
    write_file(NO_FOLDER, compressed, sizeof(compressed));
    CHECK(save(NULL, "dir", 4));

    /* The compressed file is too short. The start of the cabinet must not be used for the rest. */
    write_file(NO_FOLDER, compressed, LENGTH - 1);
    CHECK(save(NULL, "dir", 4)); /* only a part of the end marker is missing */
    write_file(NO_FOLDER, compressed, LENGTH - 100);
    CHECK(!save(NULL, "dir", 4));
    CHECK(is_wrong_size_reported);
    compressed_size = LENGTH - 100;
    CHECK(!save(NULL, "dir", 4));
    CHECK(is_early_end_reported);
    compressed_size = LENGTH;

    /* Not compressed, but it ends like compressed data */
    for (unsigned i = 0; i < LENGTH; ++i)
      content[i] = (uint8_t)(i * 7 + 1);
    memcpy(content + LENGTH - 4, "\x00\x00\xff\xff", 4);
    write_file(NO_FOLDER, content, LENGTH);
    CHECK(save(NULL, "dir", 4));
    CHECK(remove(NO_FOLDER) == 0);
  }

  CHECK(remove(OUTSIDE) == 0);
  remove("output");
  CHECK(remove("cabinet/data1.cab") == 0);
  return EXIT_SUCCESS;
}
