#ifndef SQL_HASH_H
#define SQL_HASH_H

#include<stdint.h>

#include<cutlery/dstring.h>

// merges two merkle hash values into a single one
// a value of 0 is reserved to mean "not yet computed", so this function never returns 0 :
// if the computed merge happens to be 0, it is reset to the init value and returned
uint64_t combine_merkle_hashes_for_sqltoast(uint64_t hash1, uint64_t hash2);

#define MERKEL_HASH_INIT_VALUE (0x9E3779B97F4A7C15ULL)

// internal function to hash the dstrings in this project
uint64_t hash_value_bytes_of_dstring_for_sqltoast(const dstring* value);

#endif