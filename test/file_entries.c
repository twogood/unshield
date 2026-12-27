#include <libunshield.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
  ENTRY      = 40,
  SIZE       = DESCRIPTOR + FILE_TABLE + ENTRY + 0x57,
  FILES      = 3       /* for the test of linked files */
};

static uint8_t header[SIZE + (FILES - 1) * 0x57];
static uint8_t* const descriptor = header + DESCRIPTOR;
static uint8_t* const table = header + DESCRIPTOR + FILE_TABLE;
static uint8_t* const entry = header + DESCRIPTOR + FILE_TABLE + ENTRY;

static void put32(uint8_t* p, uint32_t value)
{
  for (unsigned i = 0; i < 4; ++i)
    p[i] = (uint8_t)(value >> (8 * i));
}

/* A header with one file. Returns where its name offset is; the directory index follows it. */
static uint8_t* make_header(int version)
{
  uint8_t* name = entry + (version == 5 ? 0 : 0x3a);

  memset(header, 0, sizeof(header));
  put32(header, 0x28635349);
  put32(header + 4, version == 5 ? 0x01005201 : 0x0100600c);
  put32(header + 12, DESCRIPTOR);
  put32(header + 16, SIZE - DESCRIPTOR);
  put32(descriptor + 0x0c, FILE_TABLE);
  put32(descriptor + 0x1c, 1);      /* directories */
  put32(descriptor + 0x28, 1);      /* files */
  put32(descriptor + 0x2c, ENTRY);  /* used by InstallShield 6 */
  put32(table, DIRECTORY);
  put32(table + 4, ENTRY);          /* used by InstallShield 5 */
  memcpy(table + DIRECTORY, "dir", 4);
  memcpy(table + NAME, "file", 5);
  put32(name, NAME);
  put32(entry + (version == 5 ? 0x26 : 0x12), 100); /* data offset */
  return name;
}

static Unshield* open_header_with(size_t size, int count)
{
  Unshield* unshield;
  FILE* file = fopen("data1.cab", "wb");

  CHECK(file != NULL);
  CHECK(fwrite(header, 1, size, file) == size);
  CHECK(fclose(file) == 0);
  unshield = unshield_open("data1.cab");
  CHECK(unshield != NULL);
  CHECK(unshield_file_count(unshield) == count);
  return unshield;
}

static Unshield* open_header(size_t size)
{
  return open_header_with(size, 1);
}

static void check_damaged(size_t size)
{
  Unshield* unshield = open_header(size);
  CHECK(unshield_file_name(unshield, 0) == NULL);
  CHECK(!unshield_file_is_valid(unshield, 0));
  unshield_close(unshield);
}

/* Old compression: the end of chunk marker may also occur inside a chunk. */
static void test_marker_inside_chunk(void)
{
  enum { BLOCKS = 5, LENGTH = 40000 }; /* more than one buffer */
  static uint8_t block[LENGTH];
  static uint8_t result[BLOCKS * LENGTH + 1];
  static const uint8_t end[] = { 0, 0, 0, 0xff, 0xff }; /* empty block, ends with the marker */
  const uint8_t start[] = { 0, LENGTH & 0xff, LENGTH >> 8, (uint8_t)~LENGTH, (uint8_t)(~LENGTH >> 8) };
  const uint32_t compressed = BLOCKS * (sizeof(start) + LENGTH + sizeof(end));

  for (unsigned i = 0; i < LENGTH; ++i)
    block[i] = (uint8_t)(i * 7);
  memcpy(block + 1000, "\0\0\xff\xff\x02", 5);
  memcpy(block + LENGTH - 4, "\0\0\xff\xff", 4);

  /* the right size, one byte too much and one byte too little */
  for (int difference = 0; difference < 3; ++difference)
  {
    uint32_t expanded = BLOCKS * LENGTH + (difference == 2 ? -1 : difference);
    Unshield* unshield;
    FILE* file;

    make_header(5);
    entry[8] = 4; /* compressed */
    put32(entry + 0x0a, expanded);
    put32(entry + 0x0e, compressed);
    put32(entry + 0x26, SIZE);

    file = fopen("data1.cab", "wb");
    CHECK(file != NULL);
    CHECK(fwrite(header, 1, SIZE, file) == SIZE);
    for (int i = 0; i < BLOCKS; ++i)
    {
      CHECK(fwrite(start, 1, sizeof(start), file) == sizeof(start));
      CHECK(fwrite(block, 1, LENGTH, file) == LENGTH);
      CHECK(fwrite(end, 1, sizeof(end), file) == sizeof(end));
    }
    CHECK(fclose(file) == 0);

    unshield = unshield_open("data1.cab");
    CHECK(unshield != NULL);
    CHECK(unshield_is_old_compression(unshield));
    CHECK(unshield_file_save_old(unshield, 0, "output") == (difference == 0));
    unshield_close(unshield);

    if (difference == 0)
    {
      file = fopen("output", "rb");
      CHECK(file != NULL);
      CHECK(fread(result, 1, sizeof(result), file) == BLOCKS * LENGTH);
      CHECK(fclose(file) == 0);
      for (int i = 0; i < BLOCKS; ++i)
        CHECK(memcmp(result + i * LENGTH, block, LENGTH) == 0);
    }
  }
}

int main(void)
{
  for (int version = 5; version <= 6; ++version)
  {
    size_t complete = version == 5 ? SIZE - 0x57 + 0x3a : SIZE;
    uint8_t* name = make_header(version);
    Unshield* unshield = open_header(complete);

    CHECK(unshield_file_is_valid(unshield, 0));
    CHECK(strcmp(unshield_file_name(unshield, 0), "file") == 0);
    CHECK(strcmp(unshield_directory_name(unshield, unshield_file_directory(unshield, 0)), "dir") == 0);
    unshield_close(unshield);

    /* The entry is cut off, or somewhere else. */
    check_damaged(complete - 1);
    put32(version == 5 ? table + 4 : descriptor + 0x2c, 0x7ffffff0);
    check_damaged(complete);
    put32(version == 5 ? table + 4 : descriptor + 0x2c, 0xfffffff0);
    check_damaged(complete);

    /* The name is outside the header, or does not end. */
    make_header(version);
    put32(name, SIZE);
    check_damaged(complete);
    put32(name, 0xfffffff0);
    check_damaged(complete);
    make_header(version);
    put32(name, (uint32_t)(header + complete - 1 - table));
    header[complete - 1] = 'x';
    check_damaged(complete);

    /* The directory does not exist. */
    make_header(version);
    name[4] = 1;
    check_damaged(complete);

    /* An entry that is not used can contain anything. */
    make_header(version);
    put32(name, 0xfffffff0);
    name[4] = 1;
    put32(entry + (version == 5 ? 0x26 : 0x12), 0);
    unshield = open_header(complete);
    CHECK(!unshield_file_is_valid(unshield, 0));
    CHECK(strcmp(unshield_file_name(unshield, 0), "") == 0);
    unshield_close(unshield);
  }

  /* A file that is linked to itself */
  make_header(6);
  put32(entry + 0x4c, 0);
  entry[0x54] = 1;
  {
    Unshield* unshield = open_header(SIZE);
    CHECK(!unshield_file_save(unshield, 0, NULL));
    CHECK(!unshield_file_save_raw(unshield, 0, "output"));
    unshield_close(unshield);
  }

  /* An empty file 0, and links from 2 to 1 to 0. A damaged file 1 breaks the chain. */
  for (int damaged = 0; damaged < 2; ++damaged)
  {
    Unshield* unshield;

    make_header(6);
    put32(descriptor + 0x18, 0);
    put32(descriptor + 0x28, FILES);
    put32(entry + 0x12, 20);
    entry[0x55] = 1; /* volume */
    for (int i = 1; i < FILES; ++i)
    {
      memcpy(entry + i * 0x57, entry, 0x57);
      put32(entry + i * 0x57 + 0x4c, (uint32_t)i - 1);
      entry[i * 0x57 + 0x54] = 1;
    }
    if (damaged)
      entry[0x57] = UNSHIELD_FILE_INVALID;

    unshield = open_header_with(sizeof(header), FILES);
    CHECK(unshield_file_save_raw(unshield, 0, "output"));
    CHECK(unshield_file_save_raw(unshield, 2, "output") == !damaged);
    unshield_close(unshield);
  }

  /* A file that starts where the volume ends is stored outside it, unless the file is empty. */
  for (int version = 5; version <= 6; ++version)
  {
    static const uint8_t md5[] = { 0xd4, 0x1d, 0x8c, 0xd9, 0x8f, 0x00, 0xb2, 0x04,
                                   0xe9, 0x80, 0x09, 0x98, 0xec, 0xf8, 0x42, 0x7e };
    size_t complete = version == 5 ? SIZE - 0x57 + 0x3a : SIZE;

    for (uint8_t size = 0; size < 2; ++size)
    {
      Unshield* unshield;

      make_header(version);
      put32(descriptor + 0x18, 0);
      put32(entry + (version == 5 ? 0x26 : 0x12), (uint32_t)complete);
      entry[version == 5 ? 0x0a : 0x02] = size; /* expanded */
      entry[version == 5 ? 0x0e : 0x0a] = size; /* compressed */
      if (version == 6)
      {
        memcpy(entry + 0x1a, md5, sizeof(md5));
        entry[0x55] = 1; /* volume */
      }

      unshield = open_header(complete);
      CHECK(unshield_file_size(unshield, 0) == size);
      CHECK(unshield_file_save(unshield, 0, "output") == (size == 0));
      CHECK(unshield_file_save_old(unshield, 0, "output") == (size == 0));
      CHECK(unshield_file_save_raw(unshield, 0, "output") == (size == 0));
      unshield_close(unshield);
    }
  }
  test_marker_inside_chunk();

  CHECK(remove("output") == 0);

  CHECK(remove("data1.cab") == 0);
  return EXIT_SUCCESS;
}
