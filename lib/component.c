#include "internal.h"
#include "log.h"
#include <stdlib.h>
#include <string.h>

int unshield_component_count(Unshield* unshield)
{
  Header* header = unshield->header_list;
  return header->component_count;
}

const char* unshield_component_name(Unshield* unshield, int index)
{
  Header* header = unshield->header_list;

  if (index >= 0 && index < header->component_count)
    return header->components[index]->name;
  else
    return NULL;
}

/* Check that data at an offset from the cabinet descriptor is inside the header */
static bool unshield_header_contains(Header* header, uint32_t offset, uint32_t size)
{
  uint64_t start = (uint64_t)header->common.cab_descriptor_offset + offset;

  return start <= header->size && size <= header->size - start;
}

UnshieldComponent* unshield_component_new(Header* header, uint32_t offset)
{
  UnshieldComponent* self;
  uint8_t* p = unshield_header_get_buffer(header, offset);
  uint32_t file_group_table_offset;
  uint32_t skip = header->major_version == 0 || header->major_version == 5 ? 0x6c : 0x6b;
  unsigned i;

  /* name offset, skipped data, file group count and file group table offset */
  if (!p || !unshield_header_contains(header, offset, 4 + skip + 2 + 4))
  {
    unshield_error("Component descriptor is outside the header");
    return NULL;
  }

  self = NEW1(UnshieldComponent);
  if (!self)
    return NULL;

  self->name = unshield_header_get_string(header, READ_UINT32(p)); p += 4;

  p += skip;

  self->file_group_count = READ_UINT16(p); p += 2;
  file_group_table_offset = READ_UINT32(p); p += 4;

  if (self->file_group_count == 0)
    return self;

  if (!file_group_table_offset ||
      !unshield_header_contains(header, file_group_table_offset, self->file_group_count * 4))
  {
    unshield_error("Table of %u file groups is outside the header", self->file_group_count);
    unshield_component_destroy(self);
    return NULL;
  }

  self->file_group_names = NEW(const char*, self->file_group_count);
  if (!self->file_group_names)
  {
    unshield_component_destroy(self);
    return NULL;
  }

  p = unshield_header_get_buffer(header, file_group_table_offset);

  for (i = 0; i < self->file_group_count; i++)
  {
    self->file_group_names[i] = unshield_header_get_string(header, READ_UINT32(p)); 
    p += 4;
  }

  return self;
}

void unshield_component_destroy(UnshieldComponent* self)
{
  if (self)
  {
    FREE(self->file_group_names);
    free(self);
  }
}


