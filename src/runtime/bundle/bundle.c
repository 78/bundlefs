#include "runtime/bundle/bundle.h"

#include <string.h>

static const uint8_t kBundleMagic[BUNDLE_MAGIC_SIZE] = {'B', 'U', 'N', 'D', 'L', 'E', '\0', '\0'};

static uint16_t read_u16_le(const uint8_t* p) { return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8U)); }

static uint32_t read_u32_le(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8U) | ((uint32_t)p[2] << 16U) | ((uint32_t)p[3] << 24U);
}

static bool parse_u32_field(const cJSON* object, const char* key, uint32_t* out) {
    const cJSON* item = cJSON_GetObjectItemCaseSensitive(object, key);
    if (!cJSON_IsNumber(item)) {
        return false;
    }
    const double value = item->valuedouble;
    if (!(value >= 0.0 && value <= (double)UINT32_MAX)) {
        return false;
    }
    const uint32_t integer = (uint32_t)value;
    if ((double)integer != value) {
        return false;
    }
    *out = integer;
    return true;
}

static bool decode_entry(const bundle_t* bundle, const cJSON* item, bundle_entry_t* out) {
    if (item == NULL || item->string == NULL || item->string[0] == '\0' || !cJSON_IsObject(item)) {
        return false;
    }
    uint32_t offset = 0U;
    uint32_t entry_size = 0U;
    if (!parse_u32_field(item, "offset", &offset) || !parse_u32_field(item, "size", &entry_size)) {
        return false;
    }
    if ((offset % BUNDLE_ALIGNMENT) != 0U) {
        return false;
    }
    if ((size_t)entry_size > bundle->payload_size || (size_t)offset > bundle->payload_size - (size_t)entry_size) {
        return false;
    }
    if (out != NULL) {
        out->name = item->string;
        out->data = bundle->payload_base + offset;
        out->size = entry_size;
        out->info = item;
    }
    return true;
}

bool bundle_has_magic(const void* data, size_t size) {
    if (data == NULL || size < BUNDLE_PREFIX_SIZE) {
        return false;
    }
    return memcmp(data, kBundleMagic, BUNDLE_MAGIC_SIZE) == 0;
}

bool bundle_open(const void* data, size_t size, bundle_t* out) {
    if (out == NULL) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    if (!bundle_has_magic(data, size)) {
        return false;
    }

    const uint8_t* bytes = (const uint8_t*)data;
    const uint16_t version = read_u16_le(bytes + 8U);
    const uint16_t flags = read_u16_le(bytes + 10U);
    const uint32_t header_size = read_u32_le(bytes + 12U);

    if (version != BUNDLE_VERSION || flags != 0U || header_size == 0U || header_size > BUNDLE_MAX_HEADER_SIZE ||
        (header_size % BUNDLE_ALIGNMENT) != 0U) {
        return false;
    }
    if ((size_t)header_size > size - BUNDLE_PREFIX_SIZE) {
        return false;
    }

    const char* json_start = (const char*)(bytes + BUNDLE_PREFIX_SIZE);
    const char* json_end = NULL;
    cJSON* root = cJSON_ParseWithLengthOpts(json_start, header_size, &json_end, false);
    if (root == NULL || !cJSON_IsObject(root) || json_end == NULL) {
        cJSON_Delete(root);
        return false;
    }

    // Verify all trailing padding bytes after the JSON object are ASCII spaces (0x20).
    const char* header_end = json_start + header_size;
    if (json_end < json_start || json_end > header_end) {
        cJSON_Delete(root);
        return false;
    }
    for (const char* p = json_end; p < header_end; ++p) {
        if (*p != ' ') {
            cJSON_Delete(root);
            return false;
        }
    }

    const cJSON* meta = cJSON_GetObjectItemCaseSensitive(root, "meta");
    if (meta != NULL && !cJSON_IsObject(meta)) {
        cJSON_Delete(root);
        return false;
    }

    const cJSON* entries = cJSON_GetObjectItemCaseSensitive(root, "entries");
    if (entries != NULL && !cJSON_IsObject(entries)) {
        cJSON_Delete(root);
        return false;
    }

    out->data = bytes;
    out->size = size;
    out->payload_base = bytes + BUNDLE_PREFIX_SIZE + header_size;
    out->payload_size = size - BUNDLE_PREFIX_SIZE - header_size;
    out->root = root;
    out->meta = meta;
    out->entries = entries;

    // Validate every entry up front so subsequent lookups/iterations never yield out-of-bounds pointers.
    if (entries != NULL) {
        for (const cJSON* item = entries->child; item != NULL; item = item->next) {
            if (!decode_entry(out, item, NULL)) {
                bundle_close(out);
                return false;
            }
        }
    }
    return true;
}

void bundle_close(bundle_t* bundle) {
    if (bundle == NULL) {
        return;
    }
    if (bundle->root != NULL) {
        cJSON_Delete(bundle->root);
    }
    memset(bundle, 0, sizeof(*bundle));
}

const cJSON* bundle_meta(const bundle_t* bundle) {
    if (bundle == NULL) {
        return NULL;
    }
    return bundle->meta;
}

bool bundle_find_entry(const bundle_t* bundle, const char* name, bundle_entry_t* out) {
    if (bundle == NULL || bundle->entries == NULL || name == NULL || name[0] == '\0') {
        return false;
    }
    const cJSON* item = cJSON_GetObjectItemCaseSensitive(bundle->entries, name);
    if (item == NULL) {
        return false;
    }
    return decode_entry(bundle, item, out);
}

size_t bundle_foreach_entry(const bundle_t* bundle, bundle_entry_visitor_t visitor, void* context) {
    if (bundle == NULL || bundle->entries == NULL || visitor == NULL) {
        return 0U;
    }
    size_t visited = 0U;
    for (const cJSON* item = bundle->entries->child; item != NULL; item = item->next) {
        bundle_entry_t entry;
        if (!decode_entry(bundle, item, &entry)) {
            continue;
        }
        visited++;
        if (!visitor(&entry, context)) {
            break;
        }
    }
    return visited;
}
