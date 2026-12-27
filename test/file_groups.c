#include <libunshield.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Keep checks active in Release builds too. */
#define CHECK(condition) do { if (!(condition)) { \
  fprintf(stderr, "Line %d: %s\n", __LINE__, #condition); \
  exit(EXIT_FAILURE); } } while (0)

/* Offsets from the cabinet descriptor, which follows the common header */
enum
{
  DESCRIPTOR = 20,
  FILE_TABLE = 0x276,
  NAME       = 0x280,
  LIST       = 0x290,
  COMPONENT  = 0x2a0,
  GROUPS     = 0x320,
  MAX_GROUPS = 1000
};

static void put32(uint8_t* p, uint32_t value)
{
  for (unsigned i = 0; i < 4; ++i)
    p[i] = (uint8_t)(value >> (8 * i));
}

/* Changes the descriptor before it is written */
static void (*change)(uint8_t* descriptor);

static void no_names(uint8_t* descriptor)
{
  memset(descriptor + GROUPS, 0, MAX_GROUPS * 4);
  put32(descriptor + COMPONENT, 0);
  put32(descriptor + 0x3e, GROUPS);          /* file group list */
  put32(descriptor + GROUPS + 4, GROUPS + 16); /* descriptor, all zero */
}

static void cyclic_groups(uint8_t* descriptor)
{
  no_names(descriptor);
  put32(descriptor + GROUPS + 8, GROUPS);
}

static void cyclic_components(uint8_t* descriptor)
{
  put32(descriptor + LIST + 8, LIST);
}

static void unterminated_name(uint8_t* descriptor)
{
  memset(descriptor + GROUPS, 'a', MAX_GROUPS * 4);
  put32(descriptor + COMPONENT, GROUPS);
}

/* A header with one component, which has the given number of file groups.
   The file ends after the given number of file group table entries. */
static Unshield* open_header(unsigned version, unsigned skip, unsigned groups, unsigned entries)
{
  static uint8_t data[DESCRIPTOR + GROUPS + MAX_GROUPS * 4];
  uint8_t* descriptor = data + DESCRIPTOR;
  size_t size = DESCRIPTOR + GROUPS + entries * 4;
  FILE* file;

  memset(data, 0, sizeof(data));
  put32(data, 0x28635349);
  put32(data + 4, version);
  put32(data + 12, DESCRIPTOR);
  put32(data + 16, (uint32_t)size - DESCRIPTOR);
  put32(descriptor + 12, FILE_TABLE);
  put32(descriptor + 28, 1); /* directory count */
  put32(descriptor + 0x15a, LIST);
  memcpy(descriptor + NAME, "name", 5);
  put32(descriptor + LIST, NAME);
  put32(descriptor + LIST + 4, COMPONENT);
  put32(descriptor + COMPONENT, NAME);
  descriptor[COMPONENT + 4 + skip] = (uint8_t)groups;
  descriptor[COMPONENT + 4 + skip + 1] = (uint8_t)(groups >> 8);
  put32(descriptor + COMPONENT + 4 + skip + 2, GROUPS);
  for (unsigned i = 0; i < entries; ++i)
    put32(descriptor + GROUPS + i * 4, NAME);

  if (change)
    change(descriptor);

  file = fopen("data1.cab", "wb");
  CHECK(file != NULL);
  CHECK(fwrite(data, 1, size, file) == size);
  CHECK(fclose(file) == 0);
  return unshield_open("data1.cab");
}

int main(void)
{
  static const struct { unsigned version; unsigned skip; } formats[] = {
    { 0x01005201, 0x6c }, { 0x0100600c, 0x6b }
  };
  static const unsigned counts[] = { 0, 1, 71, 72, 97, 151, MAX_GROUPS };

  for (unsigned f = 0; f < sizeof(formats) / sizeof(formats[0]); ++f)
  {
    for (unsigned i = 0; i < sizeof(counts) / sizeof(counts[0]); ++i)
    {
      Unshield* unshield = open_header(formats[f].version, formats[f].skip, counts[i], counts[i]);
      CHECK(unshield != NULL);
      CHECK(unshield_component_count(unshield) == 1);
      CHECK(strcmp(unshield_component_name(unshield, 0), "name") == 0);
      unshield_close(unshield);

      /* The table does not fit in the header: fail, but do not abort. */
      if (counts[i])
        CHECK(open_header(formats[f].version, formats[f].skip, counts[i], counts[i] - 1) == NULL);
    }
    CHECK(open_header(formats[f].version, formats[f].skip, 0xffff, 10) == NULL);

    {
      Unshield* unshield;

      change = no_names;
      unshield = open_header(formats[f].version, formats[f].skip, 0, MAX_GROUPS);
      CHECK(unshield != NULL);
      CHECK(unshield_component_name(unshield, 0) == NULL);
      CHECK(unshield_file_group_count(unshield) == 1);
      CHECK(unshield_file_group_name(unshield, 0) == NULL);
      CHECK(unshield_file_group_find(unshield, "name") == NULL);
      unshield_close(unshield);

      change = cyclic_groups;
      CHECK(open_header(formats[f].version, formats[f].skip, 0, MAX_GROUPS) == NULL);
      change = cyclic_components;
      CHECK(open_header(formats[f].version, formats[f].skip, 0, MAX_GROUPS) == NULL);
      change = unterminated_name;
      CHECK(open_header(formats[f].version, formats[f].skip, 0, MAX_GROUPS) == NULL);
      change = NULL;
    }
  }

  CHECK(remove("data1.cab") == 0);
  return EXIT_SUCCESS;
}
