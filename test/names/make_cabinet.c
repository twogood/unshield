/* Create data1.cab with names in different encodings. Each file contains "hello". */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
  fprintf(stderr, "Line %d: %s\n", __LINE__, #condition); \
  exit(EXIT_FAILURE); } } while (0)

enum { DESCRIPTOR = 64, GROUPS = 0x276, FILE_TABLE = 0x800, SIZE = 0x1000, MAX_FILES = 8 };

typedef struct
{
  const char* name;
  const char* group;    /* of all files */
  const char* language; /* another file group, without files */
  const char* language2;
  const char* directory;
  const char* files[MAX_FILES];
} Cabinet;

static const Cabinet CABINETS[] =
{
  /* The second byte of the first character is a backslash in the directory, and ^ in the file */
  { "japanese", "Program Files", "<Support>Japanese String Tables", "<Support>English Files",
    "dir\\\x94\x5c\x97\xcd", { "\x83\x5e.txt", "\xb1.txt" } },
  { "number", "Program Files", "<Support>0x0411 Files", NULL, "", { "\x83\x5e.txt" } },
  { "western", "<Program>Files", "<Support>German Files", "<Support>French (Standard) Files",
    "sub dir. \\[1]", { "Gru\xdf.txt", "\x80.txt", "\x81.txt", "\x82.txt", "a:b?.txt", "end. ", "tab\t.txt" } },
  { "none", "Files", NULL, NULL, "", { "\xe9.txt" } },
  { "mixed", "Files", "<Support>Japanese Files", "<Support>Russian Files", "", { "\x83\x5e.txt", "\x83\x5f.txt" } },
  { "same", "My Files", NULL, NULL, "step pavement", { "a?.txt", "a*.txt", "b.txt" } }
};

static uint8_t data[SIZE + 5];
static uint32_t used; /* for strings and records, from the descriptor */

static void put32(uint8_t* p, uint32_t value)
{
  for (unsigned i = 0; i < 4; ++i)
    p[i] = (uint8_t)(value >> (8 * i));
}

static uint32_t add(const void* bytes, size_t size)
{
  uint32_t result = used;
  memcpy(data + DESCRIPTOR + used, bytes, size);
  used += (uint32_t)size;
  return result;
}

static void add_group(unsigned index, const char* name, int first, int last)
{
  uint8_t record[0x5c] = {0}, item[12] = {0};
  uint32_t name_offset = add(name, strlen(name) + 1);
  put32(record, name_offset);
  put32(record + 0x4c, (uint32_t)first);
  put32(record + 0x50, (uint32_t)last);
  put32(item, name_offset);
  put32(item + 4, add(record, sizeof(record)));
  put32(data + DESCRIPTOR + 0x3e + 4 * index, add(item, sizeof(item)));
}

static void create(const Cabinet* cabinet)
{
  uint8_t* descriptor = data + DESCRIPTOR;
  uint8_t* table = descriptor + FILE_TABLE;
  unsigned count = 0;

  while (count < MAX_FILES && cabinet->files[count])
    count++;

  put32(data, 0x28635349);
  put32(data + 4, 0x01005201);
  put32(data + 12, DESCRIPTOR);
  put32(data + 16, SIZE - DESCRIPTOR);
  put32(data + 28, 100); /* first and last file index, not used */
  put32(data + 32, 100);
  put32(descriptor + 12, FILE_TABLE);
  put32(descriptor + 20, SIZE - DESCRIPTOR - FILE_TABLE);
  put32(descriptor + 24, SIZE - DESCRIPTOR - FILE_TABLE);
  put32(descriptor + 28, 1); /* directory count */
  put32(descriptor + 40, count);

  used = GROUPS;
  add_group(0, cabinet->group, 0, (int)count - 1);
  if (cabinet->language)
    add_group(1, cabinet->language, -1, -1);
  if (cabinet->language2)
    add_group(2, cabinet->language2, -1, -1);
  CHECK(used <= FILE_TABLE);

  used = FILE_TABLE + 4 * (1 + count);
  put32(table, add(cabinet->directory, strlen(cabinet->directory) + 1) - FILE_TABLE);
  for (unsigned i = 0; i < count; ++i)
  {
    uint8_t record[0x3a] = {0};
    put32(record, add(cabinet->files[i], strlen(cabinet->files[i]) + 1) - FILE_TABLE);
    put32(record + 10, 5);
    put32(record + 14, 5);
    put32(record + 38, SIZE);
    put32(table + 4 * (1 + i), add(record, sizeof(record)) - FILE_TABLE);
  }
  CHECK(used <= SIZE - DESCRIPTOR);
  memcpy(data + SIZE, "hello", 5);
}

int main(int argc, char** argv)
{
  CHECK(argc == 2);
  for (unsigned i = 0; i < sizeof(CABINETS) / sizeof(CABINETS[0]); ++i)
  {
    if (strcmp(argv[1], CABINETS[i].name) == 0)
    {
      FILE* file = fopen("data1.cab", "wb");
      CHECK(file != NULL);
      create(&CABINETS[i]);
      CHECK(fwrite(data, 1, sizeof(data), file) == sizeof(data));
      CHECK(fclose(file) == 0);
      return EXIT_SUCCESS;
    }
  }
  return EXIT_FAILURE;
}
