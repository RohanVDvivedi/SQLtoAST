#include<sqltoast/sql_logical_tuple_def.h>

logical_tuple_def* get_new_logical_tuple_def(cy_uint initial_capacity);

cy_uint get_attrs_count_in_logical_tuple_def(const logical_tuple_def* ltd_p);

logical_attr_def* get_attr_def_by_id_from_logical_tuple_def(const logical_tuple_def* ltd_p, cy_uint position_index);

logical_attr_def* get_attr_def_by_name_from_logical_tuple_def(const logical_tuple_def* ltd_p, const dstring* name);

int exists_attr_in_logical_tuple_def(const logical_tuple_def* ltd_p, const logical_attr_def* lad_p);

logical_attr_def* push_back_new_attr_in_logical_tuple_def(logical_tuple_def* ltd_p, const dstring* name);

int remove_and_delete_attr_in_logical_tuple_def(logical_tuple_def* ltd_p, logical_attr_def* lad_p);

int move_attr_to_new_position_in_logical_tuple_def(logical_tuple_def* ltd_p, logical_attr_def* lad_p, cy_uint new_position_index);

void delete_logical_tuple_def(logical_tuple_def* ltd_p);
