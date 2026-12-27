#include <libunshield.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Keep checks active in Release builds too. */
#define CHECK(condition) do { if (!(condition)) { \
  fprintf(stderr, "Line %d: %s\n", __LINE__, #condition); \
  exit(EXIT_FAILURE); } } while (0)

#define PROGRAM_SIZE 0x200

static uint8_t installer[8192];
static size_t installer_size;
static bool wide;

static uint8_t header[832], volume1[69], volume2[69];

static void put32(uint8_t* p, uint32_t value)
{
  for (unsigned i = 0; i < 4; ++i)
    p[i] = (uint8_t)(value >> (8 * i));
}

static void add(const void* data, size_t size)
{
  CHECK(installer_size + size <= sizeof(installer));
  memcpy(installer + installer_size, data, size);
  installer_size += size;
}

static void add_text(const char* text)
{
  do
  {
    add(text, 1);
    if (wide)
      add("", 1);
  }
  while (*text++);
}

/* An empty Windows program with one section, and the start of the file list */
static void start_installer(bool use_wide, unsigned count)
{
  uint8_t data[4];

  wide = use_wide;
  memset(installer, 0, sizeof(installer));
  memcpy(installer, "MZ", 2);
  put32(installer + 60, 64);
  memcpy(installer + 64, "PE\0\0", 4);
  installer[64 + 6] = 1;                      /* one section */
  installer[64 + 20] = 0x20;                  /* size of the optional header */
  put32(installer + 64 + 24 + 0x20 + 16, 0x100);
  put32(installer + 64 + 24 + 0x20 + 20, PROGRAM_SIZE - 0x100);
  installer_size = PROGRAM_SIZE;

  if (wide)
  {
    put32(data, count);
    add(data, 4);
  }
}

static void add_file_with_size(const char* directory, const char* name, const void* data, size_t size, const char* size_text)
{
  char path[100];

  snprintf(path, sizeof(path), "%s%s", directory, name);
  add_text(name);
  add_text(path);
  add_text("0.0.0.0");
  add_text(size_text);
  add(data, size);
}

static void add_file(const char* directory, const char* name, const void* data, size_t size)
{
  char text[20];

  snprintf(text, sizeof(text), "%u", (unsigned)size);
  add_file_with_size(directory, name, data, size, text);
}

static void write_installer(size_t size)
{
  FILE* file = fopen("installer.bin", "wb");
  CHECK(file != NULL);
  CHECK(fwrite(installer, 1, size, file) == size);
  CHECK(fclose(file) == 0);
}

static Unshield* open_installer(void)
{
  write_installer(installer_size);
  return unshield_open("installer.bin");
}

static void check_opens(bool expected)
{
  Unshield* unshield = open_installer();
  CHECK((unshield != NULL) == expected);
  unshield_close(unshield);
}

/* InstallShield 5 cabinet set, with one uncompressed file that is split over two volumes */
static void common_header(uint8_t* p)
{
  put32(p, 0x28635349);
  put32(p + 4, 0x01005000);
  put32(p + 12, 20);
  put32(p + 16, 0x276);
}

static void make_volume(uint8_t* p, const char* text)
{
  common_header(p);
  put32(p + 20, 64);
  put32(p + 28, 1);
  put32(p + 32, 1);
  put32(p + 36, 64);
  put32(p + 40, 5);
  put32(p + 44, 5);
  put32(p + 48, 64);
  put32(p + 52, 5);
  put32(p + 56, 5);
  memcpy(p + 64, text, 5);
}

static void make_cabinet(void)
{
  uint8_t* descriptor = header + 20;
  uint8_t* table = descriptor + 0x276;
  uint8_t* file = table + 71;

  common_header(header);
  put32(descriptor + 12, 0x276);
  put32(descriptor + 20, 144);
  put32(descriptor + 24, 144);
  put32(descriptor + 28, 1);
  put32(descriptor + 40, 2);
  put32(table, 12);
  put32(table + 4, 13);
  put32(table + 8, 71);
  put32(file, 129);
  file[8] = UNSHIELD_FILE_SPLIT;
  put32(file + 10, 10);
  put32(file + 14, 10);
  put32(file + 38, 64);
  memcpy(table + 129, "hello.txt", 10);

  make_volume(volume1, "hello");
  make_volume(volume2, "world");
}

static void check_extract(Unshield* unshield, bool expected)
{
  CHECK(unshield != NULL);
  CHECK(unshield_file_count(unshield) == 2);
  CHECK(strcmp(unshield_file_name(unshield, 1), "hello.txt") == 0);
  CHECK(unshield_file_save(unshield, 1, "output") == expected);
  unshield_close(unshield);

  if (expected)
  {
    char output[11] = {0};
    FILE* file = fopen("output", "rb");
    CHECK(file != NULL);
    CHECK(fread(output, 1, sizeof(output), file) == 10);
    CHECK(memcmp(output, "helloworld", 10) == 0);
    CHECK(fclose(file) == 0);
  }
}

/* Callbacks that count the open files, to check that a library user's own are used */
static void* my_fopen(const char* filename, const char* modes, void* userdata)
{
  FILE* file = fopen(filename, modes);
  if (file)
  {
    ((int*)userdata)[0]++;
    ((int*)userdata)[1]++;
  }
  return file;
}
static int my_fclose(void* file, void* userdata) { ((int*)userdata)[1]--; return fclose(file); }
static int my_fseek(void* file, long int offset, int whence, void* userdata) { (void)userdata; return fseek(file, offset, whence); }
static long int my_ftell(void* file, void* userdata) { (void)userdata; return ftell(file); }
static size_t my_fread(void* p, size_t size, size_t n, void* file, void* userdata) { (void)userdata; return fread(p, size, n, file); }
static size_t my_fwrite(const void* p, size_t size, size_t n, void* file, void* userdata) { (void)userdata; return fwrite(p, size, n, file); }
static void* my_opendir(const char* name, void* userdata) { (void)name; (void)userdata; return NULL; }
static int my_closedir(void* dir, void* userdata) { (void)dir; (void)userdata; return 0; }
static struct dirent* my_readdir(void* dir, void* userdata) { (void)dir; (void)userdata; return NULL; }

int main(void)
{
  static const UnshieldIoCallbacks callbacks = { my_fopen, my_fseek, my_ftell, my_fread, my_fwrite,
    my_fclose, my_opendir, my_closedir, my_readdir };

  make_cabinet();

  for (int use_wide = 0; use_wide < 2; ++use_wide)
  {
    size_t complete;
    int files[2] = { 0, 0 };

    /* Other files before, between and after the cabinets. Names are not case-sensitive. */
    start_installer(use_wide, 7);
    add_file("Disk1\\", "setup.ini", "[Startup]", 9);
    add_file("Disk1\\", "engine32.cab", "MSCF", 4);
    add_file("Disk1\\", "data1.hdr", header, sizeof(header));
    add_file("Disk1\\", "DATA1.CAB", volume1, sizeof(volume1));
    add_file("Disk1\\", "empty.txt", "", 0);
    add_file("Disk1\\", "data2.cab", volume2, sizeof(volume2));
    add_file("Disk1\\", "setup.inx", "script", 6);
    complete = installer_size;
    check_extract(open_installer(), true);

    /* Anything can follow the list, such as a digital signature. */
    add("\x80\x15\0\0\0\2\2\0signature", 17);
    check_extract(open_installer(), true);

    check_extract(unshield_open2("installer.bin", &callbacks, files), true);
    CHECK(files[0] >= 4);
    CHECK(files[1] == 0);

    /* Cut off anywhere: never crash, and never extract the file unless both volumes are there. */
    for (size_t size = 0; size < complete; size += size < PROGRAM_SIZE ? 7 : 1)
    {
      Unshield* unshield;
      write_installer(size);
      unshield = unshield_open("installer.bin");
      if (unshield)
      {
        bool success = unshield_file_save(unshield, 1, "output");
        unshield_close(unshield);
        CHECK(success == (size >= complete - 6 - (use_wide ? 2 : 1) * (10 + 16 + 8 + 2)));
      }
    }

    /* The volumes are in different directories, and one is missing. */
    start_installer(use_wide, 3);
    add_file("Disk1\\", "data1.cab", volume1, sizeof(volume1));
    add_file("Disk1\\", "data1.hdr", header, sizeof(header));
    check_extract(open_installer(), false);
    add_file("Disk2\\", "data2.cab", volume2, sizeof(volume2));
    check_extract(open_installer(), true);
    if (!use_wide) /* the UTF-16 list has room for three files */
    {
      add_file("Other\\", "data2.cab", volume2, sizeof(volume2));
      check_extract(open_installer(), false);
      add_file("Disk1\\", "data2.cab", volume2, sizeof(volume2));
      check_extract(open_installer(), true);
    }

    /* The header alone can be opened, but not with a size that does not fit in the file or in an integer. */
    static const char* const sizes[] = { "832", "833", "4294968128", "999999999999999", "18446744073709552448", "-1", "" };
    CHECK(sizeof(header) == 832);
    for (unsigned i = 0; i < sizeof(sizes) / sizeof(sizes[0]); ++i)
    {
      start_installer(use_wide, 1);
      add_file_with_size("Disk1\\", "data1.hdr", header, sizeof(header), sizes[i]);
      check_opens(i == 0);
    }

    /* A volume cannot be read past its end. */
    start_installer(use_wide, 3);
    add_file("", "data1.hdr", header, sizeof(header));
    add_file("", "data1.cab", volume1, sizeof(volume1));
    add_file_with_size("", "data2.cab", volume2, sizeof(volume2), "67");
    check_extract(open_installer(), false);

    /* No cabinet set, and more than one */
    start_installer(use_wide, 2);
    add_file("Disk1\\", "setup.msi", "msi", 3);
    add_file("Disk1\\", "data1.cab", "MSCF, not InstallShield", 23);
    CHECK(open_installer() == NULL);

    start_installer(use_wide, 4);
    add_file("a\\", "data1.cab", volume1, sizeof(volume1));
    add_file("a\\", "data1.hdr", header, sizeof(header));
    add_file("b\\", "data1.cab", volume1, sizeof(volume1));
    add_file("b\\", "data1.hdr", header, sizeof(header));
    CHECK(open_installer() == NULL);

    /* These directories differ only in a character that is not ASCII. */
    start_installer(use_wide, 2);
    add_file("\xe9\\", "data1.hdr", header, sizeof(header));
    check_opens(true);
    add_file("\xe8\\", "data1.hdr", header, sizeof(header));
    check_opens(false);

    /* One directory name is the start of the other. */
    start_installer(use_wide, 2);
    add_file("a\\", "data1.hdr", header, sizeof(header));
    add_file("a\\b\\", "data1.hdr", header, sizeof(header));
    check_opens(false);
  }

  /* The count in a UTF-16 list limits it. */
  start_installer(true, 1);
  add_file("", "setup.ini", "", 0);
  add_file("", "data1.hdr", header, sizeof(header));
  CHECK(open_installer() == NULL);

  /* A program without a list, and with encoded files. Only the first may use a header next to it. */
  start_installer(false, 0);
  check_opens(false);
  {
    FILE* file = fopen("installer1.hdr", "wb");
    CHECK(file != NULL);
    CHECK(fwrite(header, 1, sizeof(header), file) == sizeof(header));
    CHECK(fclose(file) == 0);
  }
  check_opens(true);
  add("InstallShield\0\1\0", 16);
  check_opens(false);
  CHECK(remove("installer1.hdr") == 0);

  CHECK(remove("installer.bin") == 0);
  CHECK(remove("output") == 0);
  return EXIT_SUCCESS;
}
