/*
 * Files that start after 2 GB or 4 GB in a cabinet, and a file that is larger
 * than 4 GB. Almost all of the cabinet is a hole, so it uses little disk space.
 *
 * With the argument "slow", only the file that is larger than 4 GB is tested.
 */
#include <libunshield.h>
#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <io.h>
#include <windows.h>
#include <winioctl.h>
#define seek64 _fseeki64
#define tell64 _ftelli64
#else
#define seek64 fseek
#define tell64 ftell
#endif

/* Keep checks active in Release builds too. */
#define CHECK(condition) do { if (!(condition)) { \
  fprintf(stderr, "Line %d: %s\n", __LINE__, #condition); \
  exit(EXIT_FAILURE); } } while (0)

enum
{
  DESCRIPTOR = 20,     /* from the start of the header */
  FILE_TABLE = 0x276,  /* from the descriptor */
  DIRECTORY  = 16,     /* these are from the file table */
  NAME       = 24,
  ENTRIES    = 40,
  ENTRY_SIZE = 0x57,
  FILES      = 4,
  HEADER_SIZE = DESCRIPTOR + FILE_TABLE + ENTRIES + FILES * ENTRY_SIZE,
  SKIPPED    = 77
};

enum { AFTER_2_GB, AFTER_4_GB, SPLIT, LARGE };

#define OFFSET_2_GB   0x80000010u
#define OFFSET_4_GB   0x100000010u
#define OFFSET_SPLIT  0x100000100u
#define OFFSET_LARGE  0x1000u
#define LARGE_SIZE    0x100001000u  /* contains the data of the other files too */

static const char text[] = "after 2 GB" "after 4 GB" "split";

static const uint8_t md5[FILES][16] =
{
  { 0xda, 0x6e, 0xed, 0x3b, 0x8a, 0x50, 0x38, 0xb1,
    0x69, 0xad, 0xf5, 0xee, 0x86, 0x8d, 0xc6, 0x6e },
  { 0xd4, 0xe0, 0x0e, 0x5c, 0x1b, 0xbb, 0x86, 0x2e,
    0x5e, 0xf5, 0x2c, 0x62, 0x0a, 0xe2, 0x87, 0xa1 },
  { 0xee, 0xfe, 0xc3, 0x03, 0x07, 0x9a, 0xd1, 0x74,
    0x05, 0xc8, 0x89, 0xe0, 0x92, 0xe1, 0x05, 0xb0 },
  { 0x89, 0x7e, 0x02, 0xc4, 0x24, 0xd4, 0x87, 0x35,
    0x51, 0x3d, 0xd3, 0x48, 0x9c, 0xc3, 0x47, 0x59 }
};

static void put32(uint8_t* p, uint32_t value)
{
  for (unsigned i = 0; i < 4; ++i)
    p[i] = (uint8_t)(value >> (8 * i));
}

static void put64(uint8_t* p, uint64_t value)
{
  put32(p, (uint32_t)value);
  put32(p + 4, (uint32_t)(value >> 32));
}

static void common_header(uint8_t* p)
{
  put32(p, 0x28635349);
  put32(p + 4, 0x0100600c); /* InstallShield 6 */
}

static void write_at(FILE* file, uint64_t offset, const void* data, size_t size)
{
  CHECK(seek64(file, (int64_t)offset, SEEK_SET) == 0);
  CHECK(fwrite(data, 1, size, file) == size);
}

static void add_file(uint8_t* table, int index, uint64_t offset, uint64_t size, int flags)
{
  uint8_t* entry = table + ENTRIES + index * ENTRY_SIZE;

  entry[0] = (uint8_t)flags;
  put64(entry + 0x02, size);
  put64(entry + 0x0a, size);
  put64(entry + 0x12, offset);
  memcpy(entry + 0x1a, md5[index], sizeof(md5[index]));
  put32(entry + 0x3a, NAME);
  entry[0x55] = 1; /* volume */
}

static void make_header(void)
{
  uint8_t header[HEADER_SIZE] = {0};
  uint8_t* descriptor = header + DESCRIPTOR;
  uint8_t* table = descriptor + FILE_TABLE;
  FILE* file = fopen("data1.hdr", "wb");

  common_header(header);
  put32(header + 12, DESCRIPTOR);
  put32(header + 16, HEADER_SIZE - DESCRIPTOR);
  put32(descriptor + 0x0c, FILE_TABLE);
  put32(descriptor + 0x1c, 1);  /* directories */
  put32(descriptor + 0x28, FILES);
  put32(descriptor + 0x2c, ENTRIES);
  put32(table, DIRECTORY);
  memcpy(table + DIRECTORY, "dir", 4);
  memcpy(table + NAME, "file", 5);
  add_file(table, AFTER_2_GB, OFFSET_2_GB, 10, 0);
  add_file(table, AFTER_4_GB, OFFSET_4_GB, 10, 0);
  add_file(table, SPLIT, OFFSET_SPLIT, 5, UNSHIELD_FILE_SPLIT);
  add_file(table, LARGE, OFFSET_LARGE, LARGE_SIZE, 0);

  CHECK(file != NULL);
  CHECK(fwrite(header, 1, sizeof(header), file) == sizeof(header));
  CHECK(fclose(file) == 0);
}

/* The first three bytes of the split file are in volume 1 and the others in volume 2. */
static void make_volumes(bool is_complete)
{
  uint8_t header[20 + 64] = {0};
  FILE* file = fopen("data1.cab", "wb");

  CHECK(file != NULL);
#ifdef _WIN32
  {
    /* Otherwise Windows fills the hole with zeros */
    DWORD size;
    CHECK(DeviceIoControl((HANDLE)_get_osfhandle(_fileno(file)), FSCTL_SET_SPARSE,
          NULL, 0, NULL, 0, &size, NULL));
  }
#endif

  common_header(header);
  put32(header + 20 + 0x0c, SPLIT);         /* last file */
  put64(header + 20 + 0x28, OFFSET_SPLIT);
  put64(header + 20 + 0x30, 5);
  put64(header + 20 + 0x38, 3);
  write_at(file, 0, header, sizeof(header));
  write_at(file, OFFSET_2_GB, text, 10);
  if (is_complete)
  {
    write_at(file, OFFSET_4_GB, text + 10, 10);
    write_at(file, OFFSET_SPLIT, text + 20, 3);
    write_at(file, OFFSET_LARGE + LARGE_SIZE - 1, "", 1);
  }
  CHECK(fclose(file) == 0);

  memset(header, 0, sizeof(header));
  common_header(header);
  put32(header + 20 + 0x08, SPLIT);         /* first file */
  put32(header + 20 + 0x0c, SPLIT);
  put64(header + 20 + 0x10, sizeof(header));
  put64(header + 20 + 0x18, 5);
  put64(header + 20 + 0x20, 2);
  put64(header + 20 + 0x28, sizeof(header));
  put64(header + 20 + 0x30, 5);
  put64(header + 20 + 0x38, 2);
  file = fopen("data2.cab", "wb");
  CHECK(file != NULL);
  CHECK(fwrite(header, 1, sizeof(header), file) == sizeof(header));
  CHECK(fwrite(text + 23, 1, 2, file) == 2);
  CHECK(fclose(file) == 0);
}

/* This also compares the MD5 sums. */
static void check_file(Unshield* unshield, int index, const char* expected, size_t size)
{
  char result[32];
  FILE* file;

  CHECK(unshield_file_save(unshield, index, "output"));
  file = fopen("output", "rb");
  CHECK(file != NULL);
  CHECK(fread(result, 1, sizeof(result), file) == size);
  CHECK(memcmp(result, expected, size) == 0);
  CHECK(fclose(file) == 0);
  CHECK(remove("output") == 0);
}

/* Callbacks of a program that uses the library: the type of the offset is long int */
static void* my_fopen(const char* name, const char* modes, void* userdata)
{
  (void)userdata;
  return fopen(name, modes);
}

static int my_fseek(void* file, long int offset, int whence, void* userdata)
{
  (void)userdata;
  return seek64(file, offset, whence);
}

static long int my_ftell(void* file, void* userdata)
{
  (void)userdata;
  return (long int)tell64(file);
}

static size_t my_fread(void* data, size_t size, size_t n, void* file, void* userdata)
{
  (void)userdata;
  return fread(data, size, n, file);
}

static size_t my_fwrite(const void* data, size_t size, size_t n, void* file, void* userdata)
{
  (void)userdata;
  return fwrite(data, size, n, file);
}

static int my_fclose(void* file, void* userdata)
{
  (void)userdata;
  return fclose(file);
}

static void* my_opendir(const char* name, void* userdata)
{
  (void)userdata;
  return opendir(name);
}

static int my_closedir(void* dir, void* userdata)
{
  (void)userdata;
  return closedir(dir);
}

static struct dirent* my_readdir(void* dir, void* userdata)
{
  (void)userdata;
  return readdir(dir);
}

int main(int argc, char** argv)
{
  static const UnshieldIoCallbacks callbacks =
  {
    .fopen = my_fopen, .fseek = my_fseek, .ftell = my_ftell,
    .fread = my_fread, .fwrite = my_fwrite, .fclose = my_fclose,
    .opendir = my_opendir, .closedir = my_closedir, .readdir = my_readdir
  };
  const bool is_slow = argc > 1 && strcmp(argv[1], "slow") == 0;
  Unshield* unshield;

#ifndef _WIN32
  if (sizeof(long) < 8)
    return SKIPPED; /* fseek() cannot make such a file */
#endif

  make_header();

  if (!is_slow)
  {
    make_volumes(false);
    unshield = unshield_open2("data1.cab", &callbacks, NULL);
    CHECK(unshield != NULL);
    check_file(unshield, AFTER_2_GB, text, 10);
    unshield_close(unshield);
  }

  make_volumes(true);
  unshield = unshield_open("data1.cab");
  CHECK(unshield != NULL);
  if (is_slow)
  {
    CHECK(unshield_file_save(unshield, LARGE, NULL));
  }
  else
  {
    check_file(unshield, AFTER_2_GB, text, 10);
    check_file(unshield, AFTER_4_GB, text + 10, 10);
    check_file(unshield, SPLIT, text + 20, 5);
  }
  unshield_close(unshield);

  CHECK(remove("data1.cab") == 0);
  CHECK(remove("data2.cab") == 0);
  CHECK(remove("data1.hdr") == 0);
  return EXIT_SUCCESS;
}
