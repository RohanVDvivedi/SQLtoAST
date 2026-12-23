#include<sqltoast/sql_hash.h>

uint64_t combine_merkle_hashes_for_sqltoast(uint64_t hash1, uint64_t hash2)
{
	uint64_t h = hash1 ^ (hash2 + 0x9E3779B97F4A7C15ULL + (hash1 << 6) + (hash1 >> 2));
	h = (h ^ (h >> 30)) * 0xBF58476D1CE4E5B9ULL;
	h = (h ^ (h >> 27)) * 0x94D049BB133111EBULL;
	h = h ^ (h >> 31);

	// 0 is reserved for "not yet computed", so a computed 0 is bumped to the init value
	if(h == 0)
		h = MERKEL_HASH_INIT_VALUE;

	return h;
}

uint64_t hash_value_bytes_of_dstring_for_sqltoast(const dstring* value)
{
	const char* bytes = get_byte_array_dstring(value);
	cy_uint byte_count = get_char_count_dstring(value);
	uint64_t h = 0;
	for(cy_uint i = 0; i < byte_count; i++)
		h = (3 * h + i + 5) + (((uint64_t)((unsigned char)(bytes[i]))) * 7);
	return h;
}