/* Create data1.cab for InstallShield 5 or 6, with the files a.txt and b.txt that both
   contain "hello". They are not compressed, so only a checksum can reveal a changed byte. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
  fprintf(stderr, "Line %d: %s\n", __LINE__, #condition); \
  exit(EXIT_FAILURE); } } while (0)

enum
{
  DESCRIPTOR = 128,    /* from the start of the cabinet, after the volume header */
  GROUP_ITEM = 0x280,  /* these are from the descriptor */
  GROUP      = 0x290,
  GROUP_NAME = 0x2f0,
  FILE_TABLE = 0x300,
  DIRECTORY  = 0x10,   /* these are from the file table */
  NAMES      = 0x20,
  ENTRIES    = 0x40,
  ENTRY_SIZE = 0x57,   /* InstallShield 5 uses less */
  FILES      = 2,
  SIZE       = 0x500
};

static void put32(uint8_t* p, uint32_t value)
{
  for (unsigned i = 0; i < 4; ++i)
    p[i] = (uint8_t)(value >> (8 * i));
}

int main(int argc, char** argv)
{
  static const uint8_t md5[] = { 0x5d, 0x41, 0x40, 0x2a, 0xbc, 0x4b, 0x2a, 0x76,
                                 0xb9, 0x71, 0x9d, 0x91, 0x10, 0x17, 0xc5, 0x92 };
  static uint8_t data[SIZE + FILES * 5];
  uint8_t* descriptor = data + DESCRIPTOR;
  uint8_t* table = descriptor + FILE_TABLE;
  FILE* file;
  int version;

  CHECK(argc == 2 || argc == 3);
  version = atoi(argv[1]);
  CHECK(version == 5 || version == 6);

  put32(data, 0x28635349);
  put32(data + 4, version == 5 ? 0x01005201 : 0x0100600c);
  put32(data + 12, DESCRIPTOR);
  put32(data + 16, SIZE - DESCRIPTOR);
  put32(data + 28, 100); /* first and last file index, not used */
  put32(data + 32, 100);

  put32(descriptor + 0x0c, FILE_TABLE);
  put32(descriptor + 0x14, SIZE - DESCRIPTOR - FILE_TABLE);
  put32(descriptor + 0x18, SIZE - DESCRIPTOR - FILE_TABLE);
  put32(descriptor + 0x1c, 1);       /* directories */
  put32(descriptor + 0x28, FILES);
  put32(descriptor + 0x2c, ENTRIES); /* used by InstallShield 6 */
  put32(descriptor + 0x3e, GROUP_ITEM);

  put32(descriptor + GROUP_ITEM, GROUP_NAME);
  put32(descriptor + GROUP_ITEM + 4, GROUP);
  put32(descriptor + GROUP, GROUP_NAME);
  put32(descriptor + GROUP + (version == 5 ? 0x50 : 0x1a), FILES - 1); /* last file */
  memcpy(descriptor + GROUP_NAME, "group", 6);

  put32(table, DIRECTORY); /* an empty name */
  for (unsigned i = 0; i < FILES; ++i)
  {
    uint8_t* entry = table + ENTRIES + i * ENTRY_SIZE;
    uint32_t name = NAMES + i * 8;
    uint32_t offset = SIZE + i * 5;

    memcpy(table + name, i ? "b.txt" : "a.txt", 6);
    memcpy(data + offset, "hello", 5);
    put32(table + 4 + i * 4, ENTRIES + i * ENTRY_SIZE); /* used by InstallShield 5 */
    put32(entry + (version == 5 ? 0 : 0x3a), name);
    put32(entry + (version == 5 ? 0x0a : 0x02), 5); /* expanded size */
    put32(entry + (version == 5 ? 0x0e : 0x0a), 5); /* compressed size */
    put32(entry + (version == 5 ? 0x26 : 0x12), offset);
    if (version == 6)
    {
      memcpy(entry + 0x1a, md5, sizeof(md5));
      entry[0x55] = 1; /* volume */
    }
  }

  if (argc == 3 && strcmp(argv[2], "volume") == 0) /* the descriptor is in a .hdr file */
    put32(data + 16, 0);
  else if (argc == 3) /* damage b.txt */
    data[SIZE + 5] ^= 1;

  file = fopen("data1.cab", "wb");
  CHECK(file != NULL);
  CHECK(fwrite(data, 1, sizeof(data), file) == sizeof(data));
  CHECK(fclose(file) == 0);
  return EXIT_SUCCESS;
}
