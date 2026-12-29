#ifndef BUNDLEFS_RUNTIME_BUNDLE_H
#define BUNDLEFS_RUNTIME_BUNDLE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cJSON.h"

#ifdef __cplusplus
extern "C" {
#endif

// Generic SafeTensors-style self-describing Bundle v1 container.
//
// Layout (little-endian, 16-byte aligned payloads for zero-copy XIP mmap):
//   [0..7]            magic       = "BUNDLE\0\0"
//   [8..9]            version     = 1 (uint16)
//   [10..11]          flags       = 0 (uint16, reserved)
//   [12..15]          header_size = N (uint32, 0 < N <= BUNDLE_MAX_HEADER_SIZE, N % 16 == 0)
//   [16..16+N)        UTF-8 JSON header, right-padded with ASCII spaces (0x20):
//                       { "meta": { ... }, "entries": { "<name>": { "offset": ..., "size": ... } } }
//   [16+N..size)      contiguous binary data region; each entry offset is relative to (16 + N)
//                     and must be 16-byte aligned.
#define BUNDLE_MAGIC_SIZE 8U
#define BUNDLE_PREFIX_SIZE 16U
#define BUNDLE_VERSION 1U
#define BUNDLE_ALIGNMENT 16U
#define BUNDLE_MAX_HEADER_SIZE (16U * 1024U)

typedef struct bundle_entry {
    const char* name;     // Borrowed from JSON AST; valid until bundle_close()
    const uint8_t* data;  // Zero-copy pointer into caller's buffer; outlives bundle_close()
    uint32_t size;
    const cJSON* info;  // Entry JSON object (may carry optional fields); valid until bundle_close()
} bundle_entry_t;

typedef struct bundle {
    const uint8_t* data;
    size_t size;
    const uint8_t* payload_base;
    size_t payload_size;
    cJSON* root;           // Owned temporary JSON AST freed by bundle_close()
    const cJSON* meta;     // Optional top-level "meta" object (borrowed from root)
    const cJSON* entries;  // Optional top-level "entries" object (borrowed from root)
} bundle_t;

typedef bool (*bundle_entry_visitor_t)(const bundle_entry_t* entry, void* context);

// Fast prefix check without allocating or parsing JSON.
bool bundle_has_magic(const void* data, size_t size);

// Validates the prefix, JSON header, and every entry's bounds and 16-byte alignment.
// Does not copy payload bytes; caller must keep `data` alive while using returned pointers.
// Call bundle_close() as soon as metadata and entry pointers have been extracted so the
// temporary JSON AST is released immediately.
bool bundle_open(const void* data, size_t size, bundle_t* out);

// Releases the temporary JSON AST owned by `bundle`. Previously extracted `entry.data`
// pointers remain valid as long as the caller's underlying buffer stays alive/mapped.
void bundle_close(bundle_t* bundle);

// Returns the optional top-level "meta" JSON object, or NULL if absent.
const cJSON* bundle_meta(const bundle_t* bundle);

// Looks up a validated entry by exact name. Returns false if not found.
bool bundle_find_entry(const bundle_t* bundle, const char* name, bundle_entry_t* out);

// Visits every validated entry in JSON header order. Stops early if `visitor` returns false.
// Returns the number of entries visited.
size_t bundle_foreach_entry(const bundle_t* bundle, bundle_entry_visitor_t visitor, void* context);

#ifdef __cplusplus
}
#endif

#endif
