#include "names.h"
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef HAVE_CONFIG_H
#include "lib/unshield_config.h"
#endif
#ifdef HAVE_ICONV
#include <iconv.h>
#endif
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#define CP_WESTERN 1252

/* The longest character: 4 bytes in GB 18030 and in UTF-8 */
#define MAX_CHARACTER 4

typedef enum
{
  DECODER_NONE,     /* the encoding is not known */
  DECODER_UTF8,     /* the names are UTF-8 already */
  DECODER_WESTERN,
  DECODER_ICONV,
  DECODER_WINDOWS
} Decoder;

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

/* Code page 1252 from 0x80 to 0x9f, the rest is the same as Unicode */
static const uint16_t WESTERN[] =
{
  0x20ac, 0, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021, 0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017d, 0,
  0, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014, 0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0, 0x017e, 0x0178
};

static Decoder decoder         = DECODER_NONE;
static bool is_raw_name        = false;
static bool is_encoding_chosen = false; /* by us, so tell the user */
static bool is_hint_printed    = false;
static char encoding_name[16];
#ifdef HAVE_ICONV
static iconv_t descriptor      = (iconv_t)-1;
#endif
#ifdef _WIN32
static unsigned windows_code_page;
#endif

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

static bool open_encoding(const char* name)
{
#ifdef _WIN32
  if ((name[0] == 'C' || name[0] == 'c') && (name[1] == 'P' || name[1] == 'p'))
  {
    char* end;
    unsigned long code_page = strtoul(name + 2, &end, 10);
    if (name[2] && !*end && IsValidCodePage((UINT)code_page))
    {
      windows_code_page = (unsigned)code_page;
      decoder = DECODER_WINDOWS;
      return true;
    }
  }
#endif
#ifdef HAVE_ICONV
  descriptor = iconv_open("UTF-8", name);
  if (descriptor != (iconv_t)-1)
  {
    decoder = DECODER_ICONV;
    return true;
  }
#endif
  return false;
}

bool names_open(Unshield* unshield, const char* encoding, bool is_raw)
{
  unsigned code_page;

  if (unshield_is_unicode(unshield))
  {
    decoder = DECODER_UTF8;
    is_raw_name = is_raw;
    return true;
  }

  if (encoding)
    return open_encoding(encoding);

  is_raw_name = is_raw;
  if (is_raw)
    return true;

  code_page = select_code_page(unshield);
  if (code_page)
  {
    snprintf(encoding_name, sizeof(encoding_name), "CP%u", code_page);
    if (code_page == CP_WESTERN)
      decoder = DECODER_WESTERN;
    else
      open_encoding(encoding_name); /* if it is not available, the encoding is not known */
  }
  is_encoding_chosen = true;
  return true;
}

void names_close(void)
{
#ifdef HAVE_ICONV
  if (descriptor != (iconv_t)-1)
    iconv_close(descriptor);
  descriptor = (iconv_t)-1;
#endif
}

static void print_hint(void)
{
  if (!is_encoding_chosen || is_hint_printed)
    return;

  is_hint_printed = true;
  if (decoder == DECODER_NONE)
    fprintf(stderr, "Some names have characters in an unknown encoding. Use -e to read them, for example -e CP932.\n");
  else
    fprintf(stderr, "Names are read as %s. If they are wrong, use -e with another encoding.\n", encoding_name);
}

static size_t put_utf8(char* output, unsigned character) /* only for the BMP */
{
  if (character < 0x800)
  {
    output[0] = (char)(0xc0 | character >> 6);
    output[1] = (char)(0x80 | (character & 0x3f));
    return 2;
  }
  output[0] = (char)(0xe0 | character >> 12);
  output[1] = (char)(0x80 | (character >> 6 & 0x3f));
  output[2] = (char)(0x80 | (character & 0x3f));
  return 3;
}

/** Decode exactly the given bytes. Returns the length of the result, or 0 if they
    are not one character. */
static size_t decode_bytes(const char* input, size_t length, char* output)
{
  switch (decoder)
  {
    case DECODER_WESTERN:
    {
      unsigned c = (unsigned char)input[0];
      if (c < 0xa0)
        c = WESTERN[c - 0x80];
      return c && length == 1 ? put_utf8(output, c) : 0;
    }

#ifdef HAVE_ICONV
    case DECODER_ICONV:
    {
      char buffer[MAX_CHARACTER];
      char* from = buffer;
      char* to = output;
      size_t from_left = length, to_left = MAX_CHARACTER;

      memcpy(buffer, input, length);
      iconv(descriptor, NULL, NULL, NULL, NULL);
      /* The result is not 0 if a character was replaced with something similar */
      if (iconv(descriptor, &from, &from_left, &to, &to_left) != 0 || from_left)
        return 0;
      return (size_t)(to - output);
    }
#endif

#ifdef _WIN32
    case DECODER_WINDOWS:
    {
      WCHAR wide[2];
      int count = MultiByteToWideChar(windows_code_page, MB_ERR_INVALID_CHARS, input, (int)length, wide, 2);
      if (count <= 0)
        return 0;
      return (size_t)WideCharToMultiByte(CP_UTF8, 0, wide, count, output, MAX_CHARACTER, NULL, NULL);
    }
#endif

    default:
      return 0;
  }
}

/** Decode the character at the start of the input, which is not ASCII. Returns how many
    bytes it has, or 0 if it cannot be decoded. */
static size_t decode_character(const char* input, char* output, size_t* output_length)
{
  size_t length;

  if (decoder == DECODER_UTF8)
  {
    output[0] = input[0];
    *output_length = 1;
    return 1;
  }

  for (length = 1; length <= MAX_CHARACTER && input[length - 1]; length++)
  {
    size_t result = decode_bytes(input, length, output);
    if (result > 0)
    {
      /* Characters that are special in a path must not come from other bytes, and
         U+0080 to U+009F are control characters. */
      if (!(output[0] & 0x80) ||
          ((unsigned char)output[0] == 0xc2 && (unsigned char)output[1] < 0xa0))
        return 0;
      *output_length = result;
      return length;
    }
  }

  return 0;
}

/** Returns false if the output is too small */
static bool convert_name(const char* name, char* output, size_t size, bool is_path, bool make_lowercase)
{
  char* start = output; /* of this part of the path */
  const char* end = output + size;

  for (;;)
  {
    unsigned char c = (unsigned char)*name;
    char text[MAX_CHARACTER + 1];
    size_t length = 1;
    size_t used = 1;

    if (is_path && (c == '/' || c == '\\' || c == '\0') && !is_raw_name)
    {
      /* Windows removes spaces and dots at the end of a name. Keep "." and "..",
         they are checked later. */
      size_t part = (size_t)(output - start);
      if (part > 0 && (output[-1] == ' ' || output[-1] == '.') &&
          !(part == 1 && start[0] == '.') && !(part == 2 && start[0] == '.' && start[1] == '.'))
        output[-1] = '_';
    }

    if (c == '\0')
      break;

    text[0] = (char)c;
    if (is_path && (c == '/' || c == '\\'))
      text[0] = '/';
    else if (is_raw_name)
    {
      /* keep it */
    }
    else if (c >= 0x80)
    {
      print_hint();
      used = decode_character(name, text, &length);
    }
    else if (c < 0x20 || c == 0x7f)
      used = 0;
    else if (is_path && strchr("<>:\"|?*", c))
      text[0] = '_';
    else if (make_lowercase)
      text[0] = (char)tolower(c);

    if (used == 0) /* a different code for each byte, so that different names stay different */
    {
      length = (size_t)snprintf(text, sizeof(text), "%%%02X", c);
      used = 1;
    }

    if ((size_t)(end - output) <= length)
      return false;
    memcpy(output, text, length);
    output += length;
    name += used;
    if (is_path && text[0] == '/')
      start = output;
  }

  *output = '\0';
  return true;
}

char* name_to_utf8(const char* name)
{
  size_t size = name ? strlen(name) * MAX_CHARACTER + 1 : 1;
  char* result = malloc(size);

  if (result && (!name || !convert_name(name, result, size, false, false)))
    result[0] = '\0';
  return result;
}

bool append_name(char* path, size_t size, const char* name, bool make_lowercase)
{
  size_t length = strlen(path);
  return length < size && convert_name(name, path + length, size - length, true, make_lowercase);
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
