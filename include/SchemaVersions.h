#ifndef EDAI_SCHEMA_VERSIONS_H
#define EDAI_SCHEMA_VERSIONS_H

namespace edai {
namespace schema {

// P0 contract anchors. These versions describe the on-disk/request shapes
// already understood by the current loaders; they do not add file headers yet.
inline constexpr int kPersona = 1;
inline constexpr int kMemoryBank = 2;  // layer files use the v2 event format
inline constexpr int kMemoryFacts = 1;
inline constexpr int kRelationshipBook = 1;
inline constexpr int kContextTrace = 1;

}  // namespace schema
}  // namespace edai

#endif
