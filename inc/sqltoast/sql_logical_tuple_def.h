#ifndef SQL_LOGICAL_TUPLE_DEF_H
#define SQL_LOGICAL_TUPLE_DEF_H

#include<cutlery/arraylist.h>
#include<cutlery/hashmap.h>
#include<cutlery/bst.h>
#include<cutlery/dstring.h>

typedef struct logical_tuple_def logical_tuple_def;
struct logical_tuple_def
{
	dstring name;

	arraylist attr_defs_by_pos_id;

	hashmap attr_defs_by_name;
};

typedef struct logical_attr_def logical_attr_def;
struct logical_attr_def
{
	cy_uint position_index;

	dstring name;

	// embed node while it lives in attr_defs_by_name
	bstnode embed_node_by_name;

	// attributes for the user below

	void* value;
};

logical_tuple_def* get_new_logical_tuple_def(const dstring* name, cy_uint initial_capacity);

cy_uint get_attrs_count_in_logical_tuple_def(const logical_tuple_def* ltd_p);

// get functions find the right attribute in the data strutucre and returns the internal pointer
logical_attr_def* get_attr_def_by_position_from_logical_tuple_def(const logical_tuple_def* ltd_p, cy_uint position_index);
logical_attr_def* get_attr_def_by_name_from_logical_tuple_def(const logical_tuple_def* ltd_p, const dstring* name);

logical_attr_def* get_attr_def_by_identifier_from_logical_tuple_def(const logical_tuple_def* ltd_p, const dstring* identifier);

int exists_attr_in_logical_tuple_def(const logical_tuple_def* ltd_p, const logical_attr_def* lad_p);

// inserts a new fresh attribute at the last position_index in this logical_tuple_def
// returns pointer to the inserted attribute in the datastructure
logical_attr_def* push_back_new_attr_in_logical_tuple_def(logical_tuple_def* ltd_p, const dstring* name);
void push_back_all_from_logical_tuple_def(logical_tuple_def* ltd_p, const logical_tuple_def* from_ltd_p, int with_from_specification);

logical_attr_def* push_back_new_attr_in_logical_tuple_def_dup_name_safe(logical_tuple_def* ltd_p, const dstring* name);
int push_back_all_from_logical_tuple_def_dup_name_safe(logical_tuple_def* ltd_p, const logical_tuple_def* from_ltd_p, int with_from_specification); // this function returns 0, if a duplicate name was encountered and so it completed only partial insert

// moves all latter attributes at one lesser position_index
int remove_and_delete_attr_in_logical_tuple_def(logical_tuple_def* ltd_p, logical_attr_def* lad_p);

// moves an existing attr to new_position_index from the current position_index, attr_defs_by_name index remains unchanged
int move_attr_to_new_position_in_logical_tuple_def(logical_tuple_def* ltd_p, logical_attr_def* lad_p, cy_uint new_position_index);

void delete_logical_tuple_def(logical_tuple_def* ltd_p);

logical_tuple_def* get_intersecting_attributes_for_logical_tuple_defs(const dstring* name, const logical_tuple_def* ltd1_p, const logical_tuple_def* ltd2_p);

#include<sqltoast/sql_expression.h>

// uses variables as identifiers to get matches
void matching_attrs_from_logical_tuple_def(const sql_expression* expr, const logical_tuple_def* ltd_p, arraylist* matching_sub_expr, arraylist* matching_attrs);

#endif