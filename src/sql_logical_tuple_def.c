#include<sqltoast/sql_logical_tuple_def.h>

#include<stdlib.h>

static cy_uint hash_attr_def_by_name(const void* lad_vp)
{
	const logical_attr_def* lad_p = lad_vp;
	cy_uint hash = 0;
	const unsigned char* bytes = (unsigned char*) get_byte_array_dstring(&(lad_p->name));
	for(cy_uint i = 0; i < get_char_count_dstring(&(lad_p->name)); i++)
		hash = (3 * hash + i + 5) + (bytes[i] * 7);
	return hash;
}

static int compare_attr_defs_by_name(const void* lad1_vp, const void* lad2_vp)
{
	const logical_attr_def* lad1_p = lad1_vp;
	const logical_attr_def* lad2_p = lad2_vp;
	return compare_dstring(&(lad1_p->name), &(lad2_p->name));
}

logical_tuple_def* get_new_logical_tuple_def(const dstring* name, cy_uint initial_capacity)
{
	logical_tuple_def* ltd_p = malloc(sizeof(logical_tuple_def));

	if(!init_copy_dstring(&(ltd_p->name), name))
		exit(-1);

	if(!initialize_arraylist(&(ltd_p->attr_defs_by_pos_id), initial_capacity))
		exit(-1);

	if(!initialize_hashmap(&(ltd_p->attr_defs_by_name), ELEMENTS_AS_RED_BLACK_BST, (initial_capacity / 3) + 8, &simple_hasher(hash_attr_def_by_name), &simple_comparator(compare_attr_defs_by_name), offsetof(logical_attr_def, embed_node_by_name)))
		exit(-1);

	return ltd_p;
}

cy_uint get_attrs_count_in_logical_tuple_def(const logical_tuple_def* ltd_p)
{
	return get_element_count_arraylist(&(ltd_p->attr_defs_by_pos_id));
}

logical_attr_def* get_attr_def_by_id_from_logical_tuple_def(const logical_tuple_def* ltd_p, cy_uint position_index)
{
	return (logical_attr_def*) get_from_front_of_arraylist(&(ltd_p->attr_defs_by_pos_id), position_index);
}

logical_attr_def* get_attr_def_by_name_from_logical_tuple_def(const logical_tuple_def* ltd_p, const dstring* name)
{
	return (logical_attr_def*) find_equals_in_hashmap(&(ltd_p->attr_defs_by_name), &((const logical_attr_def){.name = get_dstring_pointing_to_dstring(name)}));
}

int exists_attr_in_logical_tuple_def(const logical_tuple_def* ltd_p, const logical_attr_def* lad_p)
{
	return lad_p == get_attr_def_by_id_from_logical_tuple_def(ltd_p, lad_p->position_index);
}

logical_attr_def* push_back_new_attr_in_logical_tuple_def(logical_tuple_def* ltd_p, const dstring* name);

int remove_and_delete_attr_in_logical_tuple_def(logical_tuple_def* ltd_p, logical_attr_def* lad_p);

int move_attr_to_new_position_in_logical_tuple_def(logical_tuple_def* ltd_p, logical_attr_def* lad_p, cy_uint new_position_index);

void delete_logical_tuple_def(logical_tuple_def* ltd_p);
