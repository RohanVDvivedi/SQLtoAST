%{
#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#include<sqltoast/sqltoast.h>

// destructor functions only needed here and nowhere else
void delete_columns_to_be_set(columns_to_be_set* c);
void delete_projection(projection* p);
void destroy_relation_input(relation_input* ri_p);
void delete_join_with(join_with* j);
void delete_order_by(order_by* o);
void delete_dstring(dstring* s);
void delete_table_element(sql_table_element* te_p);
#include<sqltoast/arraylist_deleter.h>
%}

%code requires {
	#include<sqltoast/sqltoast.h>
}

/* Enable reentrant parser */
%define api.pure full

/* make all external symbol use sql as prefix */
%define api.prefix {sql}

%lex-param   { void* scanner }

%parse-param { void* scanner }
%parse-param { struct sql** sql_ast }

%start sql_root

%union {
	sql* sql_query;

	sql_dql* dql_query;

	sql_dml* dml_query;

	sql_cte* cte;

	sql_ddl* ddl_query;

	sql_table_element* tab_element;

	columns_to_be_set* attribute_assignment;

	sql_tcl* tcl_cmd;

	projection* projection;

	join_with* join_with;

	order_by* order_by;

	sql_expression* expr;

	arraylist ptr_list;

	arraylist ptr_lists[2]; // useful for list of when and then statements

	relation_input rel_input;

	sql_type* data_type;

	uint64_t uval;
	int64_t ival;

	uint64_t uvals[8];
	int64_t ivals[8];

	dstring sval; // for any other lexeme
}
/* standard destructors */
%destructor { delete_sql($$); } <sql_query>
%destructor { delete_dql($$); } <dql_query>
%destructor { delete_dml($$); } <dml_query>
%destructor { delete_cte($$); } <cte>
%destructor { delete_ddl($$); } <ddl_query>
%destructor { delete_table_element($$); } <tab_element>
%destructor { delete_columns_to_be_set($$); } <attribute_assignment>
%destructor { delete_tcl($$); } <tcl_cmd>
%destructor { delete_projection($$); } <projection>
%destructor { delete_join_with($$); } <join_with>
%destructor { delete_order_by($$); } <order_by>
%destructor { delete_sql_expr($$); } <expr>
%destructor { destroy_relation_input(&($$)); } <rel_input>
%destructor { delete_sql_type($$); } <data_type>
%destructor { deinit_dstring(&($$)); } <sval>

/* catch illegal characters and fail */
%token ILLEGAL_CHARACTER

/* SQL */
%type <sql_query> sql_query

/* DQL query */
%type <dql_query> dql_query
%type <dql_query> dql_query_body

/* SELECT query */
%type <dql_query> select_query
%type <ptr_list> projection_list
%destructor { delete_all_and_deinitialize_arraylist_1d(&($$), (void(*)(void*))delete_projection); } projection_list
%type <projection> projection
%type <rel_input> rel_input
%type <ptr_list> join_clauses
%destructor { delete_all_and_deinitialize_arraylist_1d(&($$), (void(*)(void*))delete_join_with); } join_clauses
%type <join_with> join_clause
%type <expr> where_clause
%type <ptr_list> group_by_clause
%destructor { delete_all_and_deinitialize_arraylist_1d(&($$), (void(*)(void*))delete_sql_expr); } group_by_clause
%type <expr> having_clause
%type <ptr_list> order_by_clause
%type <ptr_list> order_by_expr_and_dir_list
%destructor { delete_all_and_deinitialize_arraylist_1d(&($$), (void(*)(void*))delete_order_by); } order_by_clause order_by_expr_and_dir_list
%type <order_by> order_by_expr_and_dir
%type <expr> offset_clause
%type <expr> limit_clause

%type <dql_query> values_query
%type <ptr_list> values_rows_list
%destructor { delete_all_and_deinitialize_arraylist_2d(&($$), (void(*)(void*))delete_sql_expr); } values_rows_list

%type <uval> set_op_mod

%token INTERSECT
%token UNION
%token EXCEPT
%token DISTINCT

%token VALUES

%token SELECT
%token UNIQUE
%token FROM
%token JOIN
%token ON
%token WHERE
%token GROUP
%token BY
%token HAVING
%token ORDER
%token LIMIT
%token OFFSET

%token USING
%token INNER
%token OUTER
%token LEFT
%token RIGHT
%token FULL
%token CROSS
%token LATERAL
%token NATURAL

%type <uval> projection_all_or_distinct

%type <uval> lateral_opt
%type <uval> join_type
%type <ptr_list> identifier_list
%destructor { delete_all_and_deinitialize_arraylist_1d(&($$), (void(*)(void*))delete_dstring); } identifier_list

%token ASC
%token DESC

/* DML query */
%type <dml_query> dml_query

/* INSERT query */
%type <dml_query> insert_query

%token INSERT
%token INTO

/* UPDATE query */
%type <dml_query> update_query
%type <ptr_list> set_clause
%type <ptr_list> attribute_assignment_list
%destructor { delete_all_and_deinitialize_arraylist_1d(&($$), (void(*)(void*))delete_columns_to_be_set); } set_clause attribute_assignment_list
%type <attribute_assignment> attribute_assignment

%token UPDATE
%token DEFAULT

%type <ptr_list> defaultable_expr_list
%destructor { delete_all_and_deinitialize_arraylist_1d(&($$), (void(*)(void*))delete_sql_expr); } defaultable_expr_list
%type <expr> defaultable_expr

/* DELETE query */
%type <dml_query> delete_query

%token DELETE

%token RETURNING

/* CTEs */

%type <ptr_list> cte_list
%destructor { delete_all_and_deinitialize_arraylist_1d(&($$), (void(*)(void*))delete_cte); } cte_list
%type <cte> cte

%type <uval> recursive_opt

%token RECURSIVE

/* DDL queries */
%type <ddl_query> ddl_query

%type <ddl_query> create_query
%type <ddl_query> alter_query
%type <ddl_query> drop_query
%type <ddl_query> truncate_query

%type <ptr_list> table_elements
%destructor { delete_all_and_deinitialize_arraylist_1d(&($$), (void(*)(void*))delete_table_element); } table_elements

%type <tab_element> table_element
%type <tab_element> column_def
%type <tab_element> constraint_def

%type <ddl_query> create_schema_query
%type <ddl_query> create_view_query
%type <ddl_query> create_index_query

%type <ddl_query> alter_database_catalog_schema_query
%type <ddl_query> alter_table_query
%type <ddl_query> alter_view_index_function_procedure_query

%type <uval> alterable_database_catalog_schema
%type <uval> alterable_view_index_function_procedure

%type <sval> constraint_name_opt

%type <uval> object_type
%type <uval> drop_behavior
%type <uval> view_check_option_opt
%type <uval> unique_index_opt

%token CREATE
%token DROP
%token ALTER
%token TRUNCATE

%token CATALOG
%token DATABASE
%token SCHEMA
%token TABLE
%token VIEW
%token INDEX
%token FUNCTION
%token PROCEDURE
%token TYPE
%token DOMAIN
%token SEQUENCE
%token TRIGGER

%token AUTHORIZATION

%token CONSTRAINT
%token PRIMARY_KEY
%token FOREIGN_KEY
%token REFERENCES
%token CHECK

%token OPTION
%token LOCAL
%token CASCADED

%token INCLUDE

%token RENAME
%token COLUMN
%token ADD_STRING

%token RESTRICT
%token CASCADE

/* TCL command */
%type <tcl_cmd> tcl_cmd

%token START
%token _BEGIN_
%token TRANSACTION
%token ROLLBACK
%token COMMIT
%token RELEASE
%token TO
%token SAVEPOINT
%token WORK
%token SET
%token CHARACTERISTICS

%token READ
%token WRITE
%token ONLY
%token ISOLATION_LEVEL
%token UNCOMMITTED
%token COMMITTED
%token REPEATABLE
%token SERIALIZABLE

%type <uvals> tx_mods
%type <uval> access_mode
%type <uval> isolation_level

/* SQL EXPRESSION */
%type <expr> expr
%type <ptr_list> expr_list
%destructor { delete_all_and_deinitialize_arraylist_1d(&($$), (void(*)(void*))delete_sql_expr); } expr_list
%type <expr> bool_literal
%type <expr> func_expr
%type <expr> sub_query_expr
%type <ptr_lists> when_then_lists
%destructor { delete_all_and_deinitialize_arraylist_1d(&($$[0]), (void(*)(void*))delete_sql_expr); delete_all_and_deinitialize_arraylist_1d(&($$[1]), (void(*)(void*))delete_sql_expr); } when_then_lists
%type <expr> else_opt

%type <uval> aggregate_distinct_opt

/* SQL DATA TYPE */
%type <data_type> type
%type <uval> type_name
%type <ivals> dims_list
%type <ivals> integer_list
%type <ival> integer
%type <uval> with_or_without_timezone

%token <sval> PARAMETER
%token <sval> IDENTIFIER
%token <sval> INTEGER
%token <sval> NUMBER
%token <sval> STRING

%token TRUE
%token FALSE
%token UNKNOWN
%token _NULL_

%token OPEN_BRACKET
%token CLOSE_BRACKET

%token NEG
%token B_NOT
%token L_NOT

%token ADD
%token MUL
%token DIV
%token MOD

%token GT
%token GTE
%token LT
%token LTE
%token EQ
%token NEQ

%type <uval> cmp_rhs_quantifier

%token ANY
%token ALL

%token B_AND
%token B_OR
%token B_XOR

%token L_AND
%token L_OR
%token L_XOR

%token L_SHIFT
%token R_SHIFT

%token CONCAT
%token LIKE

%token IS

%token BETWEEN

%token IN
%token COMMA

%token EXISTS

%token CAST
%token AS

%token CASE
%token WHEN
%token THEN
%token ELSE
%token END

/* sql type names and needed tokens */

%token BOOL

%token BIT

%token SMALLINT
%token INT
%token BIGINT

%token REAL
%token DOUBLE
%token FLOAT

%token DECIMAL
%token NUMERIC

%token TEXT
%token CHAR
%token VARCHAR
%token STRING_TYPE_NAME

%token CLOB
%token BLOB
%token BINARY

%token DATE
%token TIME
%token TIMESTAMP

%token WITH
%token WITHOUT
%token ZONE

%token ARRAY

%token OPEN_SQUARE_BRACKET
%token CLOSE_SQUARE_BRACKET

/* Precedence + Associativity */

/* Lowest precedence first (so Bison gives them the lowest binding) */
%right WITH

%left UNION EXCEPT
%left INTERSECT

%left L_OR
%left L_XOR
%left L_AND
%right L_NOT

%nonassoc EXISTS
%nonassoc EXISTS_PREC

%nonassoc IS
%nonassoc IS_PREC
%nonassoc BETWEEN
%nonassoc BETWEEN_PREC
%nonassoc IN
%nonassoc IN_PREC
%left EQ NEQ GT GTE LT LTE LIKE LIKE_PREC

%left B_OR
%left B_XOR
%left B_AND
%left L_SHIFT R_SHIFT

%left CONCAT

%left ADD NEG
%left MUL DIV MOD

%right UMINUS UPLUS
%right B_NOT

%%

sql_root :
			sql_query 							{(*sql_ast) = $1;}

sql_query :
			expr								{$$ = malloc(sizeof(sql)); $$->type = EXPR; $$->expr = $1;}
			| dql_query 						{$$ = malloc(sizeof(sql)); $$->type = DQL; $$->dql_query = $1;}
			| dml_query 						{$$ = malloc(sizeof(sql)); $$->type = DML; $$->dml_query = $1;}
			| ddl_query 						{$$ = malloc(sizeof(sql)); $$->type = DDL; $$->ddl_query = $1;}
			| tcl_cmd 							{$$ = malloc(sizeof(sql)); $$->type = TCL; $$->tcl_cmd = $1;}

tcl_cmd :
			start_tx_keywords tx_mods							{$$ = new_tcl(START_TX_TCL_CMD); $$->isolation_level = $2[0]; $$->mode = $2[1];}
			| COMMIT work_opt									{$$ = new_tcl(COMMIT_TCL_CMD);}
			| ROLLBACK work_opt									{$$ = new_tcl(ROLLBACK_TCL_CMD);}
			| SAVEPOINT IDENTIFIER								{$$ = new_tcl(SAVEPOINT_TCL_CMD); $$->savepoint_name = $2;}
			| RELEASE SAVEPOINT IDENTIFIER						{$$ = new_tcl(RELEASE_SAVEPOINT_TCL_CMD); $$->savepoint_name = $3;}
			| ROLLBACK work_opt TO SAVEPOINT IDENTIFIER			{$$ = new_tcl(ROLLBACK_TO_SAVEPOINT_TCL_CMD); $$->savepoint_name = $5;}
			| SET TRANSACTION tx_mods							{$$ = new_tcl(SET_TX_TCL_CMD); $$->isolation_level = $3[0]; $$->mode = $3[1];}
			| SET TRANSACTION CHARACTERISTICS tx_mods			{$$ = new_tcl(SET_TX_CHARACTERISTICS_TCL_CMD); $$->isolation_level = $4[0]; $$->mode = $4[1];}

start_tx_keywords :
			START TRANSACTION 				{}
			| _BEGIN_						{}
			| _BEGIN_ TRANSACTION 			{}

tx_mods :
		access_mode 								{$$[0] = ISO_UNSPECIFIED; $$[1] = $1;}
		| isolation_level 							{$$[0] = $1; $$[1] = TX_ACC_RW_UNSPECIFIED;}
		| access_mode COMMA isolation_level		 	{$$[0] = $3; $$[1] = $1;}
		| isolation_level COMMA access_mode 		{$$[0] = $1; $$[1] = $3;}

access_mode :
				READ WRITE 				{$$ = TX_ACC_RW_READ_WRITE;}
				| READ ONLY 			{$$ = TX_ACC_RW_READ_ONLY;}

isolation_level :
				ISOLATION_LEVEL READ UNCOMMITTED 		{$$ = ISO_READ_UNCOMMITTED;}
				| ISOLATION_LEVEL READ COMMITTED 		{$$ = ISO_READ_COMMITTED;}
				| ISOLATION_LEVEL REPEATABLE READ  		{$$ = ISO_REPEATABLE_READ;}
				| ISOLATION_LEVEL SERIALIZABLE 			{$$ = ISO_SERIALIZABLE;}

work_opt :
						{}
			| WORK 		{}

ddl_query :
			create_query 			{$$ = $1;}
			| alter_query 			{$$ = $1;}
			| drop_query 			{$$ = $1;}
			| truncate_query 		{$$ = $1;}

create_query :
			CREATE CATALOG IDENTIFIER 												{$$ = new_ddl(CREATE_QUERY, SQL_CATALOG); $$->object_name = $3;}
			| CREATE DATABASE IDENTIFIER 											{$$ = new_ddl(CREATE_QUERY, SQL_DATABASE); $$->object_name = $3;}
			| create_schema_query													{$$ = $1;}
			| CREATE TABLE IDENTIFIER OPEN_BRACKET table_elements CLOSE_BRACKET 	{$$ = new_ddl(CREATE_QUERY, SQL_TABLE); $$->object_name = $3; $$->create_table_query.table_elements = $5;}
			| create_view_query 													{$$ = $1;}
			| create_index_query 													{$$ = $1;}

table_elements :
			table_element 								{initialize_arraylist(&($$), 8); push_back_to_arraylist(&($$), $1);}
			| table_elements COMMA table_element 		{if(is_full_arraylist(&($1)) && !expand_arraylist(&($1))) exit(-1); push_back_to_arraylist(&($1), $3); $$ = $1;}

table_element :
			column_def 				{$$ = $1;}
			| constraint_def 		{$$ = $1;}

column_def :
			IDENTIFIER type 																						{$$ = malloc(sizeof(sql_table_element)); init_table_element($$, SQL_COLUMN); $$->column_def.column_name = $1; $$->column_def.type = $2;}
			| column_def constraint_name_opt L_NOT _NULL_ 															{if($1->column_def.is_not_null){delete_table_element($1); deinit_dstring(&($2)); YYABORT;} $1->column_def.is_not_null = 1; $$->column_def.is_not_null_constraint_name = $2; $$ = $1;}
			| column_def constraint_name_opt PRIMARY_KEY 															{if($1->column_def.is_primary_key){delete_table_element($1); deinit_dstring(&($2)); YYABORT;} $1->column_def.is_primary_key = 1; $1->column_def.is_primary_key_constraint_name = $2; $$ = $1;}
			| column_def constraint_name_opt UNIQUE 																{if($1->column_def.is_unique){delete_table_element($1); deinit_dstring(&($2)); YYABORT;} $1->column_def.is_unique = 1; $$->column_def.is_unique_constraint_name = $2; $$ = $1;}
			| column_def constraint_name_opt REFERENCES IDENTIFIER OPEN_BRACKET IDENTIFIER CLOSE_BRACKET 			{if($1->column_def.is_foreign_key){delete_table_element($1); deinit_dstring(&($2)); deinit_dstring(&($4)); deinit_dstring(&($6)); YYABORT;} $1->column_def.is_foreign_key = 1; $$->column_def.foreign_table = $4; $$->column_def.foreign_column = $6; $$->column_def.is_foreign_key_constraint_name = $2; $$ = $1;}
			| column_def constraint_name_opt REFERENCES IDENTIFIER  												{if($1->column_def.is_foreign_key){delete_table_element($1); deinit_dstring(&($2)); deinit_dstring(&($4)); YYABORT;} $1->column_def.is_foreign_key = 1; $$->column_def.foreign_table = $4; $$->column_def.is_foreign_key_constraint_name = $2; $$ = $1;}
			| column_def DEFAULT expr 																				{if($1->column_def.default_value != NULL){delete_table_element($1); delete_sql_expr($3); YYABORT;}  $1->column_def.default_value = $3; $$ = $1;}
			| column_def constraint_name_opt CHECK OPEN_BRACKET expr CLOSE_BRACKET 									{if(is_full_arraylist(&($1->column_def.constraint_check_exprs)) && !expand_arraylist(&($1->column_def.constraint_check_exprs))) exit(-1); push_back_to_arraylist(&($1->column_def.constraint_check_exprs), $5); if(is_full_arraylist(&($1->column_def.constraint_check_names)) && !expand_arraylist(&($1->column_def.constraint_check_names))) exit(-1); dstring* t = malloc(sizeof(dstring)); (*t) = $2; push_back_to_arraylist(&($1->column_def.constraint_check_names), t); $$ = $1;}

constraint_def :
			constraint_name_opt PRIMARY_KEY OPEN_BRACKET identifier_list CLOSE_BRACKET																			{$$ = malloc(sizeof(sql_table_element)); init_table_element($$, SQL_CONSTRAINT); $$->constraint_def.type = SQL_PRIMARY_KEY; $$->constraint_def.constraint_name = $1; $$->constraint_def.column_list = $4;}
			| constraint_name_opt UNIQUE OPEN_BRACKET identifier_list CLOSE_BRACKET																				{$$ = malloc(sizeof(sql_table_element)); init_table_element($$, SQL_CONSTRAINT); $$->constraint_def.type = SQL_UNIQUE_KEY; $$->constraint_def.constraint_name = $1; $$->constraint_def.column_list = $4;}
			| constraint_name_opt FOREIGN_KEY OPEN_BRACKET identifier_list CLOSE_BRACKET REFERENCES IDENTIFIER OPEN_BRACKET identifier_list CLOSE_BRACKET		{$$ = malloc(sizeof(sql_table_element)); init_table_element($$, SQL_CONSTRAINT); $$->constraint_def.type = SQL_FOREIGN_KEY; $$->constraint_def.constraint_name = $1; $$->constraint_def.column_list = $4; $$->constraint_def.foreign_table = $7; $$->constraint_def.foreign_column_list = $9;}
			| constraint_name_opt CHECK OPEN_BRACKET expr CLOSE_BRACKET 																						{$$ = malloc(sizeof(sql_table_element)); init_table_element($$, SQL_CONSTRAINT); $$->constraint_def.type = SQL_CONSTRAINT_CHECK; $$->constraint_def.constraint_name = $1; $$->constraint_def.constraint_check_expr = $4;}

constraint_name_opt :
										{init_empty_dstring(&($$), 0);}
			| CONSTRAINT IDENTIFIER 	{$$ = $2;}

create_schema_query :
					CREATE SCHEMA IDENTIFIER 											{$$ = new_ddl(CREATE_QUERY, SQL_SCHEMA); $$->object_name = $3;}
					| CREATE SCHEMA IDENTIFIER AUTHORIZATION IDENTIFIER					{$$ = new_ddl(CREATE_QUERY, SQL_SCHEMA); $$->object_name = $3; $$->create_schema_query.authorization = $5;}
					| CREATE SCHEMA AUTHORIZATION IDENTIFIER 							{$$ = new_ddl(CREATE_QUERY, SQL_SCHEMA); $$->object_name = $4; init_copy_dstring(&($$->create_schema_query.authorization), &($4));}

create_view_query :
					CREATE VIEW IDENTIFIER AS dql_query view_check_option_opt 			{$$ = new_ddl(CREATE_QUERY, SQL_VIEW); $$->object_name = $3; $$->create_view_query.view_query = $5; $$->create_view_query.check_option = $6;}
					| CREATE VIEW IDENTIFIER OPEN_BRACKET identifier_list CLOSE_BRACKET AS dql_query view_check_option_opt 			{$$ = new_ddl(CREATE_QUERY, SQL_VIEW); $$->object_name = $3; $$->create_view_query.column_list = $5; $$->create_view_query.view_query = $8; $$->create_view_query.check_option = $9;}

view_check_option_opt :
														{$$ = CHECK_OPTION_NONE;}
					| WITH CHECK OPTION  				{$$ = CHECK_OPTION_CASCADED;}
					| WITH LOCAL CHECK OPTION  			{$$ = CHECK_OPTION_LOCAL;}
					| WITH CASCADED CHECK OPTION  		{$$ = CHECK_OPTION_CASCADED;}

create_index_query :
					CREATE unique_index_opt INDEX IDENTIFIER ON IDENTIFIER OPEN_BRACKET order_by_expr_and_dir_list CLOSE_BRACKET 	{$$ = new_ddl(CREATE_QUERY, SQL_INDEX); $$->object_name = $4; $$->create_index_query.is_unique = $2; $$->create_index_query.table_name = $6; $$->create_index_query.key_exprs = $8;}
					| create_index_query INCLUDE OPEN_BRACKET expr_list CLOSE_BRACKET 								{if(get_element_count_arraylist(&($1->create_index_query.include_exprs)) > 0){delete_ddl($1); delete_all_and_deinitialize_arraylist_1d(&($4), (void(*)(void*))delete_sql_expr); YYABORT;} $1->create_index_query.include_exprs = $4; $$ = $1;}
					| create_index_query WHERE expr 																	{if($1->create_index_query.where_expr != NULL){delete_ddl($1); delete_sql_expr($3); YYABORT;} $1->create_index_query.where_expr = $3; $$ = $1;}
					| create_index_query USING IDENTIFIER 															{if(!is_empty_dstring(&($1->create_index_query.using_index_type))){delete_ddl($1); deinit_dstring(&($3)); YYABORT;} $1->create_index_query.using_index_type = $3; $$ = $1;}

unique_index_opt :
								{$$ = 0;}
				| UNIQUE 		{$$ = 1;}

alter_query :
			alter_database_catalog_schema_query 					{$$ = $1;}
			| alter_table_query 									{$$ = $1;}
			| alter_view_index_function_procedure_query 			{$$ = $1;}

alter_database_catalog_schema_query :
									ALTER alterable_database_catalog_schema IDENTIFIER RENAME TO IDENTIFIER 		{$$ = new_ddl(ALTER_QUERY, $2); $$->object_name = $3; $$->alter_rename_only.new_name = $6;}

alterable_database_catalog_schema :
						CATALOG 			{$$ = SQL_CATALOG;}
						| DATABASE 			{$$ = SQL_DATABASE;}
						| SCHEMA 			{$$ = SQL_SCHEMA;}

alter_table_query :
					ALTER TABLE IDENTIFIER RENAME TO IDENTIFIER 									{$$ = new_ddl(ALTER_QUERY, SQL_TABLE); $$->object_name = $3; $$->alter_table_query.type = SQL_ALTER_RENAME; $$->alter_table_query.new_name = $6;}
					| ALTER TABLE IDENTIFIER SET SCHEMA IDENTIFIER 									{$$ = new_ddl(ALTER_QUERY, SQL_TABLE); $$->object_name = $3; $$->alter_table_query.type = SQL_ALTER_SET_SCHEMA; $$->alter_table_query.new_name = $6;}

					| ALTER TABLE IDENTIFIER ADD_STRING column_opt column_def						{$$ = new_ddl(ALTER_QUERY, SQL_TABLE); $$->object_name = $3; $$->alter_table_query.type = SQL_ALTER_TABLE_ADD_COLUMN; $$->alter_table_query.add_table_element = $6;}
					| ALTER TABLE IDENTIFIER ADD_STRING constraint_def 								{$$ = new_ddl(ALTER_QUERY, SQL_TABLE); $$->object_name = $3; $$->alter_table_query.type = SQL_ALTER_TABLE_ADD_CONSTRAINT; $$->alter_table_query.add_table_element = $5;}

					| ALTER TABLE IDENTIFIER ALTER column_opt IDENTIFIER SET DEFAULT expr			{$$ = new_ddl(ALTER_QUERY, SQL_TABLE); $$->object_name = $3; $$->alter_table_query.type = SQL_ALTER_TABLE_SET_COLUMN_DEFAULT; $$->alter_table_query.column_name = $6; $$->alter_table_query.new_column_default_value = $9;}
					| ALTER TABLE IDENTIFIER ALTER column_opt IDENTIFIER DROP DEFAULT 				{$$ = new_ddl(ALTER_QUERY, SQL_TABLE); $$->object_name = $3; $$->alter_table_query.type = SQL_ALTER_TABLE_DROP_COLUMN_DEFAULT; $$->alter_table_query.column_name = $6;}

					| ALTER TABLE IDENTIFIER ALTER column_opt IDENTIFIER SET L_NOT _NULL_			{$$ = new_ddl(ALTER_QUERY, SQL_TABLE); $$->object_name = $3; $$->alter_table_query.type = SQL_ALTER_TABLE_SET_COLUMN_NOT_NULL; $$->alter_table_query.column_name = $6;}
					| ALTER TABLE IDENTIFIER ALTER column_opt IDENTIFIER DROP L_NOT _NULL_ 			{$$ = new_ddl(ALTER_QUERY, SQL_TABLE); $$->object_name = $3; $$->alter_table_query.type = SQL_ALTER_TABLE_DROP_COLUMN_NOT_NULL; $$->alter_table_query.column_name = $6;}

					| ALTER TABLE IDENTIFIER ALTER column_opt IDENTIFIER TYPE type					{$$ = new_ddl(ALTER_QUERY, SQL_TABLE); $$->object_name = $3; $$->alter_table_query.type = SQL_ALTER_TABLE_SET_COLUMN_TYPE; $$->alter_table_query.column_name = $6; $$->alter_table_query.new_column_type = $8;}

					| ALTER TABLE IDENTIFIER RENAME column_opt IDENTIFIER TO IDENTIFIER				{$$ = new_ddl(ALTER_QUERY, SQL_TABLE); $$->object_name = $3; $$->alter_table_query.type = SQL_ALTER_TABLE_RENAME_COLUMN; $$->alter_table_query.column_name = $6; $$->alter_table_query.new_column_name = $8;}
					| ALTER TABLE IDENTIFIER RENAME CONSTRAINT IDENTIFIER TO IDENTIFIER 			{$$ = new_ddl(ALTER_QUERY, SQL_TABLE); $$->object_name = $3; $$->alter_table_query.type = SQL_ALTER_TABLE_RENAME_CONSTRAINT; $$->alter_table_query.constraint_name = $6; $$->alter_table_query.new_constraint_name = $8;}

					| ALTER TABLE IDENTIFIER DROP column_opt IDENTIFIER drop_behavior				{$$ = new_ddl(ALTER_QUERY, SQL_TABLE); $$->object_name = $3; $$->alter_table_query.type = SQL_ALTER_TABLE_DROP_COLUMN; $$->alter_table_query.column_name = $6; $$->drop_behavior = $7;}
					| ALTER TABLE IDENTIFIER DROP CONSTRAINT IDENTIFIER drop_behavior 				{$$ = new_ddl(ALTER_QUERY, SQL_TABLE); $$->object_name = $3; $$->alter_table_query.type = SQL_ALTER_TABLE_DROP_CONSTRAINT; $$->alter_table_query.constraint_name = $6; $$->drop_behavior = $7;}

column_opt :
							{}
			| COLUMN 		{}

alter_view_index_function_procedure_query :
									ALTER alterable_view_index_function_procedure IDENTIFIER RENAME TO IDENTIFIER 			{$$ = new_ddl(ALTER_QUERY, $2); $$->object_name = $3; $$->alter_rename_and_set_schema_query.type = SQL_ALTER_RENAME; $$->alter_rename_and_set_schema_query.new_name = $6;}
									| ALTER alterable_view_index_function_procedure IDENTIFIER SET SCHEMA IDENTIFIER 		{$$ = new_ddl(ALTER_QUERY, $2); $$->object_name = $3; $$->alter_rename_and_set_schema_query.type = SQL_ALTER_SET_SCHEMA; $$->alter_rename_and_set_schema_query.new_name = $6;}

alterable_view_index_function_procedure :
							VIEW 				{$$ = SQL_VIEW;}
							| INDEX 			{$$ = SQL_INDEX;}
							| FUNCTION 			{$$ = SQL_FUNCTION;}
							| PROCEDURE 		{$$ = SQL_PROCEDURE;}

drop_query :
			DROP object_type IDENTIFIER drop_behavior 			{$$ = new_ddl(DROP_QUERY, $2); $$->object_name = $3; $$->drop_behavior = $4;}

drop_behavior :
									{$$ = DROP_RESTRICT;}
				| RESTRICT 			{$$ = DROP_RESTRICT;}
				| CASCADE 			{$$ = DROP_CASCADE;}

truncate_query :
			TRUNCATE TABLE IDENTIFIER 							{$$ = new_ddl(TRUNCATE_QUERY, SQL_TABLE); $$->object_name = $3;}

object_type :
			CATALOG 			{$$ = SQL_CATALOG;}
			| DATABASE 			{$$ = SQL_DATABASE;}
			| SCHEMA 			{$$ = SQL_SCHEMA;}
			| TABLE 			{$$ = SQL_TABLE;}
			| VIEW 				{$$ = SQL_VIEW;}
			| INDEX 			{$$ = SQL_INDEX;}
			| FUNCTION 			{$$ = SQL_FUNCTION;}
			| PROCEDURE 		{$$ = SQL_PROCEDURE;}
			| TYPE 				{$$ = SQL_TYPE;}
			| DOMAIN 			{$$ = SQL_DOMAIN;}
			| SEQUENCE 			{$$ = SQL_SEQUENCE;}
			| TRIGGER 			{$$ = SQL_TRIGGER;}

dml_query :
			insert_query 								{$$ = $1;}
			| update_query 								{$$ = $1;}
			| delete_query 								{$$ = $1;}
			| OPEN_BRACKET dml_query CLOSE_BRACKET 		{$$ = $2;}
			| WITH recursive_opt cte_list dml_query 	{$4->with_ctes = $3; $4->with_recursive_ctes = $2; $$ = $4;}

recursive_opt :
							{$$ = 0;}
			| RECURSIVE 	{$$ = 1;}

insert_query :
			INSERT INTO IDENTIFIER dql_query																			{$$ = new_dml(INSERT_QUERY); $$->insert_query.table_name = $3; $$->insert_query.input_data_query = $4;}
			| INSERT INTO IDENTIFIER OPEN_BRACKET identifier_list CLOSE_BRACKET dql_query								{$$ = new_dml(INSERT_QUERY); $$->insert_query.table_name = $3; $$->insert_query.column_name_list = $5; $$->insert_query.input_data_query = $7;}
			| INSERT INTO IDENTIFIER dql_query RETURNING projection_list												{$$ = new_dml(INSERT_QUERY); $$->insert_query.table_name = $3; $$->insert_query.input_data_query = $4; $$->returning_projections = $6;}
			| INSERT INTO IDENTIFIER OPEN_BRACKET identifier_list CLOSE_BRACKET dql_query RETURNING projection_list		{$$ = new_dml(INSERT_QUERY); $$->insert_query.table_name = $3; $$->insert_query.column_name_list = $5; $$->insert_query.input_data_query = $7; $$->returning_projections = $9;}

update_query :
			UPDATE IDENTIFIER set_clause where_clause 								{$$ = new_dml(UPDATE_QUERY); $$->update_query.table_name = $2; $$->update_query.values_to_be_set = $3; $$->update_query.where_expr = $4;}
			| UPDATE IDENTIFIER set_clause where_clause RETURNING projection_list 	{$$ = new_dml(UPDATE_QUERY); $$->update_query.table_name = $2; $$->update_query.values_to_be_set = $3; $$->update_query.where_expr = $4; $$->returning_projections = $6;}

set_clause :
			SET attribute_assignment_list 			{$$ = $2;}

attribute_assignment_list :
			attribute_assignment 											{initialize_arraylist(&($$), 8); push_back_to_arraylist(&($$), $1);}
			| attribute_assignment_list COMMA attribute_assignment 			{if(is_full_arraylist(&($1)) && !expand_arraylist(&($1))) exit(-1); push_back_to_arraylist(&($1), $3); $$ = $1;}

attribute_assignment :
			IDENTIFIER EQ defaultable_expr 																		{$$ = new_columns_to_be_set(1); dstring* t = malloc(sizeof(dstring)); (*t) = $1; push_back_to_arraylist(&($$->column_names), t); push_back_to_arraylist(&($$->value_exprs), $3);}
			| OPEN_BRACKET identifier_list CLOSE_BRACKET EQ OPEN_BRACKET defaultable_expr_list CLOSE_BRACKET 	{$$ = new_columns_to_be_set(0); $$->column_names = $2; $$->value_exprs = $6;}

defaultable_expr_list :
			defaultable_expr 											{initialize_expr_list(&($$)); insert_in_expr_list(&($$), $1);}
			| defaultable_expr_list COMMA defaultable_expr 				{insert_in_expr_list(&($1), $3); $$ = $1;}

defaultable_expr :
			expr 			{$$ = $1;}
			| DEFAULT 		{$$ = NULL;}

delete_query :
			DELETE FROM IDENTIFIER where_clause 								{$$ = new_dml(DELETE_QUERY); $$->delete_query.table_name = $3; $$->delete_query.where_expr = $4;}
			| DELETE FROM IDENTIFIER where_clause RETURNING projection_list 	{$$ = new_dml(DELETE_QUERY); $$->delete_query.table_name = $3; $$->delete_query.where_expr = $4; $$->returning_projections = $6;}

dql_query :
			dql_query_body order_by_clause offset_clause limit_clause {
				if((!is_empty_arraylist(&($2)) && !is_empty_arraylist(&($1->ordered_by))) || ($3 != NULL && $1->offset_expr != NULL) || ($4 != NULL && $1->limit_expr != NULL))
				{
					if(!is_empty_arraylist(&($2))) delete_all_and_deinitialize_arraylist_1d(&($2), (void(*)(void*))delete_order_by);
					if($3 != NULL) delete_sql_expr($3);
					if($4 != NULL) delete_sql_expr($4);
					delete_dql($1);
					{YYABORT;}
				}
				$$ = $1;
				if(!is_empty_arraylist(&($2))) $$->ordered_by = $2;
				if($3 != NULL) $$->offset_expr = $3;
				if($4 != NULL) $$->limit_expr = $4;
			}
			| WITH recursive_opt cte_list dql_query 			{$4->with_ctes = $3; $4->with_recursive_ctes = $2; $$ = $4;}

dql_query_body :
			dql_query_body UNION set_op_mod dql_query_body			{$$ = new_dql(SET_OPERATION); $$->set_operation.op_type = SQL_SET_UNION; $$->set_operation.op_mod = $3; $$->set_operation.left = $1; $$->set_operation.right = $4;}
			| dql_query_body EXCEPT set_op_mod dql_query_body		{$$ = new_dql(SET_OPERATION); $$->set_operation.op_type = SQL_SET_EXCEPT; $$->set_operation.op_mod = $3; $$->set_operation.left = $1; $$->set_operation.right = $4;}
			| dql_query_body INTERSECT set_op_mod dql_query_body	{$$ = new_dql(SET_OPERATION); $$->set_operation.op_type = SQL_SET_INTERSECT; $$->set_operation.op_mod = $3; $$->set_operation.left = $1; $$->set_operation.right = $4;}
			| select_query 											{$$ = $1;}
			| values_query 											{$$ = $1;}
			| OPEN_BRACKET dql_query CLOSE_BRACKET					{$$ = $2;}

values_query :
			VALUES values_rows_list 					{$$ = new_dql(VALUES_QUERY); $$->values_query.values = $2;}

values_rows_list :
			OPEN_BRACKET defaultable_expr_list CLOSE_BRACKET 								{initialize_arraylist(&$$, 1); arraylist* t = malloc(sizeof(arraylist)); (*t) = $2; push_back_to_arraylist(&$$, t);}
			| values_rows_list COMMA OPEN_BRACKET defaultable_expr_list CLOSE_BRACKET 		{if(is_full_arraylist(&($1)) && !expand_arraylist(&($1))) exit(-1); arraylist* t = malloc(sizeof(arraylist)); (*t) = $4; push_back_to_arraylist(&($1), t); $$ = $1;}

set_op_mod :
							{$$ = SQL_RESULT_SET_DISTINCT;}
			| ALL 			{$$ = SQL_RESULT_SET_ALL;}
			| DISTINCT 		{$$ = SQL_RESULT_SET_DISTINCT;}

select_query :
			SELECT projection_all_or_distinct projection_list FROM rel_input join_clauses where_clause group_by_clause having_clause {
				$$ = new_dql(SELECT_QUERY);
				$$->select_query.projection_mode = $2;
				$$->select_query.projections = $3;
				$$->select_query.has_base_input = 1;
				$$->select_query.base_input = $5;
				$$->select_query.joins_with = $6;
				$$->select_query.where_expr = $7;
				$$->select_query.group_by = $8;
				$$->select_query.having_expr = $9;
			}
			| SELECT projection_all_or_distinct projection_list {
				$$ = new_dql(SELECT_QUERY);
				$$->select_query.projection_mode = $2;
				$$->select_query.projections = $3;
			}

projection_all_or_distinct :
														{$$ = SQL_RESULT_SET_ALL;}
								| ALL 					{$$ = SQL_RESULT_SET_ALL;}
								| DISTINCT 				{$$ = SQL_RESULT_SET_DISTINCT;}
								| UNIQUE 				{$$ = SQL_RESULT_SET_DISTINCT;}

projection_list :
					projection 											{initialize_arraylist(&($$), 8); push_back_to_arraylist(&($$), $1);}
					| projection_list COMMA projection  				{if(is_full_arraylist(&($1)) && !expand_arraylist(&($1))) exit(-1); push_back_to_arraylist(&($1), $3); $$ = $1;}

projection :
					expr 													{$$ = malloc(sizeof(projection)); (*$$) = (projection){$1, new_copy_dstring(&get_dstring_pointing_to_cstring(""))};}
					| expr AS IDENTIFIER 									{$$ = malloc(sizeof(projection)); (*$$) = (projection){$1, $3};}
					| expr IDENTIFIER 										{$$ = malloc(sizeof(projection)); (*$$) = (projection){$1, $2};}

rel_input :
			IDENTIFIER 																								{init_relation_input(&$$, $1, new_copy_dstring(&get_dstring_pointing_to_cstring("")));}
			| IDENTIFIER AS IDENTIFIER																				{init_relation_input(&$$, $1, $3);}
			| IDENTIFIER IDENTIFIER																					{init_relation_input(&$$, $1, $2);}
			| OPEN_BRACKET dql_query CLOSE_BRACKET 																	{init_sub_query_relation_input(&$$, $2, new_copy_dstring(&get_dstring_pointing_to_cstring("")));}
			| OPEN_BRACKET dql_query CLOSE_BRACKET AS IDENTIFIER 													{init_sub_query_relation_input(&$$, $2, $5);}
			| OPEN_BRACKET dql_query CLOSE_BRACKET IDENTIFIER 														{init_sub_query_relation_input(&$$, $2, $4);}
			| OPEN_BRACKET dql_query CLOSE_BRACKET AS IDENTIFIER OPEN_BRACKET identifier_list CLOSE_BRACKET			{init_sub_query_relation_input(&$$, $2, $5); $$.columns_as = $7;}
			| OPEN_BRACKET dql_query CLOSE_BRACKET IDENTIFIER OPEN_BRACKET identifier_list CLOSE_BRACKET			{init_sub_query_relation_input(&$$, $2, $4); $$.columns_as = $6;}
			| func_expr 																							{init_function_call_relation_input(&$$, $1, new_copy_dstring(&get_dstring_pointing_to_cstring("")));}
			| func_expr AS IDENTIFIER																				{init_function_call_relation_input(&$$, $1, $3);}
			| func_expr IDENTIFIER																					{init_function_call_relation_input(&$$, $1, $2);}
			| func_expr AS IDENTIFIER OPEN_BRACKET identifier_list CLOSE_BRACKET									{init_function_call_relation_input(&$$, $1, $3); $$.columns_as = $5;}
			| func_expr IDENTIFIER OPEN_BRACKET identifier_list CLOSE_BRACKET										{init_function_call_relation_input(&$$, $1, $2); $$.columns_as = $4;}

join_clauses :
												{initialize_arraylist(&($$), 0);}
				| join_clause 					{initialize_arraylist(&($$), 8); push_back_to_arraylist(&($$), $1);}
				| join_clauses join_clause 		{if(is_full_arraylist(&($1)) && !expand_arraylist(&($1))) exit(-1); push_back_to_arraylist(&($1), $2); $$ = $1;}

join_clause : 
				join_type JOIN lateral_opt rel_input ON expr													{$$ = malloc(sizeof(join_with)); $$->type = $1; $$->is_lateral = $3; $$->input = $4; $$->condition_type = ON_EXPR_JOIN_CONDITION; $$->on_expr = $6;}
				| join_type JOIN lateral_opt rel_input USING OPEN_BRACKET identifier_list CLOSE_BRACKET			{$$ = malloc(sizeof(join_with)); $$->type = $1; $$->is_lateral = $3; $$->input = $4; $$->condition_type = USING_JOIN_CONDITION; $$->using_cols = $7;}
				| NATURAL join_type JOIN lateral_opt rel_input													{$$ = malloc(sizeof(join_with)); $$->type = $2; $$->is_lateral = $4; $$->input = $5; $$->condition_type = NATURAL_JOIN_CONDITION;}
				| CROSS JOIN lateral_opt rel_input																{$$ = malloc(sizeof(join_with)); $$->type = CROSS_JOIN; $$->is_lateral = $3; $$->input = $4; $$->condition_type = NO_JOIN_CONDITION;}


join_type :
			 							{$$ = INNER_JOIN;}
			| INNER 					{$$ = INNER_JOIN;}
			| LEFT outer_opt 			{$$ = LEFT_JOIN;}
			| RIGHT outer_opt 			{$$ = RIGHT_JOIN;}
			| FULL outer_opt 			{$$ = FULL_JOIN;}

outer_opt :
							{}
				| OUTER 	{}

lateral_opt :
							{$$ = 0;}
				| LATERAL 	{$$ = 1;}

identifier_list :
				IDENTIFIER 								{dstring* t = malloc(sizeof(dstring)); (*t) = $1; initialize_arraylist(&($$), 8); push_back_to_arraylist(&($$), t);}
				| identifier_list COMMA IDENTIFIER 		{dstring* t = malloc(sizeof(dstring)); (*t) = $3; if(is_full_arraylist(&($1)) && !expand_arraylist(&($1))) exit(-1); push_back_to_arraylist(&($1), t); $$ = $1;}

where_clause :
										{$$ = NULL;}
				| WHERE expr 			{$$ = $2;}

group_by_clause :
										{initialize_arraylist(&($$), 0);}
				| GROUP BY expr_list 	{$$ = $3;}

having_clause :
										{$$ = NULL;}
				| HAVING expr 			{$$ = $2;}

order_by_clause :
															{initialize_arraylist(&($$), 0);}
				| ORDER BY order_by_expr_and_dir_list 		{$$ = $3;}

order_by_expr_and_dir_list :
				order_by_expr_and_dir 											{initialize_arraylist(&($$), 8); push_back_to_arraylist(&($$), $1);}
				| order_by_expr_and_dir_list COMMA order_by_expr_and_dir 		{if(is_full_arraylist(&($1)) && !expand_arraylist(&($1))) exit(-1); push_back_to_arraylist(&($1), $3); $$ = $1;}

order_by_expr_and_dir :
				expr 					{$$ = malloc(sizeof(order_by)); $$->ordering_expr = $1; $$->dir = ORDER_BY_ASC;}
				| expr ASC 				{$$ = malloc(sizeof(order_by)); $$->ordering_expr = $1; $$->dir = ORDER_BY_ASC;}
				| expr DESC 			{$$ = malloc(sizeof(order_by)); $$->ordering_expr = $1; $$->dir = ORDER_BY_DESC;}

offset_clause :
										{$$ = NULL;}
				| OFFSET expr 			{$$ = $2;}

limit_clause :
										{$$ = NULL;}
				| LIMIT expr 			{$$ = $2;}

cte_list :
										{initialize_arraylist(&($$), 0);}
			| cte 						{initialize_arraylist(&($$), 8); push_back_to_arraylist(&($$), $1);}
			| cte_list COMMA cte 		{push_back_to_arraylist(&($1), $3); $$ = $1;}

cte :
		IDENTIFIER AS dql_query													{sql_cte* cte = new_cte(CTE_DQL); cte->cte_name = $1; cte->dql_query = $3; $$ = cte;}
		| IDENTIFIER OPEN_BRACKET identifier_list CLOSE_BRACKET AS dql_query	{sql_cte* cte = new_cte(CTE_DQL); cte->cte_name = $1; cte->cte_column_names = $3; cte->dql_query = $6; $$ = cte;}
		| IDENTIFIER AS dml_query 												{sql_cte* cte = new_cte(CTE_DML); cte->cte_name = $1; cte->dml_query = $3; $$ = cte;}
		| IDENTIFIER OPEN_BRACKET identifier_list CLOSE_BRACKET AS dml_query 	{sql_cte* cte = new_cte(CTE_DML); cte->cte_name = $1; cte->cte_column_names = $3; cte->dml_query = $6; $$ = cte;}

expr :
			OPEN_BRACKET expr CLOSE_BRACKET 														{$$ = $2;}

			| L_NOT expr 																			{$$ = new_unary_sql_expr(SQL_LOGNOT, $2);}

			| expr EQ expr																			{$$ = new_compare_sql_expr(SQL_EQ, SQL_CMP_NONE, $1, $3);}
			| expr NEQ expr 																		{$$ = new_compare_sql_expr(SQL_NEQ, SQL_CMP_NONE, $1, $3);}
			| expr GT expr 																			{$$ = new_compare_sql_expr(SQL_GT, SQL_CMP_NONE, $1, $3);}
			| expr GTE expr 																		{$$ = new_compare_sql_expr(SQL_GTE, SQL_CMP_NONE, $1, $3);}
			| expr LT expr 																			{$$ = new_compare_sql_expr(SQL_LT, SQL_CMP_NONE, $1, $3);}
			| expr LTE expr 																		{$$ = new_compare_sql_expr(SQL_LTE, SQL_CMP_NONE, $1, $3);}

			| expr EQ cmp_rhs_quantifier OPEN_BRACKET dql_query	CLOSE_BRACKET						{$$ = new_compare_sql_expr(SQL_EQ, $3, $1, $5);}
			| expr NEQ cmp_rhs_quantifier OPEN_BRACKET dql_query CLOSE_BRACKET						{$$ = new_compare_sql_expr(SQL_NEQ, $3, $1, $5);}
			| expr GT cmp_rhs_quantifier OPEN_BRACKET dql_query CLOSE_BRACKET						{$$ = new_compare_sql_expr(SQL_GT, $3, $1, $5);}
			| expr GTE cmp_rhs_quantifier OPEN_BRACKET dql_query CLOSE_BRACKET						{$$ = new_compare_sql_expr(SQL_GTE, $3, $1, $5);}
			| expr LT cmp_rhs_quantifier OPEN_BRACKET dql_query CLOSE_BRACKET						{$$ = new_compare_sql_expr(SQL_LT, $3, $1, $5);}
			| expr LTE cmp_rhs_quantifier OPEN_BRACKET dql_query CLOSE_BRACKET						{$$ = new_compare_sql_expr(SQL_LTE, $3, $1, $5);}

			| expr LIKE expr %prec LIKE_PREC														{$$ = new_binary_sql_expr(SQL_LIKE, $1, $3);}
			| expr L_NOT LIKE expr %prec LIKE_PREC													{$$ = new_unary_sql_expr(SQL_LOGNOT, new_binary_sql_expr(SQL_LIKE, $1, $4));}

			| expr IN OPEN_BRACKET expr_list CLOSE_BRACKET %prec IN_PREC							{$$ = new_in_sql_expr($1, NULL, $4);}
			| expr L_NOT IN OPEN_BRACKET expr_list CLOSE_BRACKET %prec IN_PREC						{$$ = new_unary_sql_expr(SQL_LOGNOT, new_in_sql_expr($1, NULL, $5));}

			| expr IN OPEN_BRACKET dql_query CLOSE_BRACKET %prec IN_PREC							{arraylist t; initialize_arraylist(&t, 0); $$ = new_in_sql_expr($1, $4, t);}
			| expr L_NOT IN OPEN_BRACKET dql_query CLOSE_BRACKET %prec IN_PREC						{arraylist t; initialize_arraylist(&t, 0); $$ = new_unary_sql_expr(SQL_LOGNOT, new_in_sql_expr($1, $5, t));}

			| expr BETWEEN expr L_AND expr %prec BETWEEN_PREC										{$$ = new_between_sql_expr($1, $3, $5);}
			| expr L_NOT BETWEEN expr L_AND expr %prec BETWEEN_PREC									{$$ = new_unary_sql_expr(SQL_LOGNOT, new_between_sql_expr($1, $4, $6));}

			| expr IS bool_literal %prec IS_PREC													{$$ = new_binary_sql_expr(SQL_IS, $1, $3);}
			| expr IS L_NOT bool_literal %prec IS_PREC 												{$$ = new_unary_sql_expr(SQL_LOGNOT, new_binary_sql_expr(SQL_IS, $1, $4));}

			| expr L_AND expr 																		{$$ = new_binary_sql_expr(SQL_LOGAND, $1, $3);}
			| expr L_OR expr 																		{$$ = new_binary_sql_expr(SQL_LOGOR, $1, $3);}
			| expr L_XOR expr 																		{$$ = new_binary_sql_expr(SQL_LOGXOR, $1, $3);}

			| INTEGER 																				{$$ = new_valued_sql_expr(SQL_NUM, $1);}
			| NUMBER																				{$$ = new_valued_sql_expr(SQL_NUM, $1);}
			| STRING																				{$$ = new_valued_sql_expr(SQL_STR, $1);}
			| PARAMETER 																			{$$ = new_parameter_sql_expr($1);}
			| IDENTIFIER																			{$$ = new_valued_sql_expr(SQL_VAR, $1);}
			| MUL																					{$$ = new_valued_sql_expr(SQL_VAR, new_dstring("*", 1));}
			| TRUE																					{$$ = new_const_non_valued_sql_expr(SQL_TRUE);}
			| FALSE																					{$$ = new_const_non_valued_sql_expr(SQL_FALSE);}
			| _NULL_																				{$$ = new_const_non_valued_sql_expr(SQL_NULL);}
			| UNKNOWN																				{$$ = new_const_non_valued_sql_expr(SQL_UNKNOWN);}

			| B_NOT expr 																			{$$ = new_unary_sql_expr(SQL_BITNOT, $2);}
			| NEG expr %prec UMINUS																	{$$ = new_unary_sql_expr(SQL_NEG, $2);}
			| ADD expr %prec UPLUS																	{$$ = $2;}

			| expr MUL expr 																		{$$ = new_binary_sql_expr(SQL_MUL, $1, $3);}
			| expr DIV expr 																		{$$ = new_binary_sql_expr(SQL_DIV, $1, $3);}
			| expr MOD expr 																		{$$ = new_binary_sql_expr(SQL_MOD, $1, $3);}

			| expr ADD expr 																		{$$ = new_binary_sql_expr(SQL_ADD, $1, $3);}
			| expr NEG expr 																		{$$ = new_binary_sql_expr(SQL_SUB, $1, $3);}

			| expr B_AND expr 																		{$$ = new_binary_sql_expr(SQL_BITAND, $1, $3);}
			| expr B_OR expr 																		{$$ = new_binary_sql_expr(SQL_BITOR, $1, $3);}
			| expr B_XOR expr 																		{$$ = new_binary_sql_expr(SQL_BITXOR, $1, $3);}

			| expr L_SHIFT expr 																	{$$ = new_binary_sql_expr(SQL_LSHIFT, $1, $3);}
			| expr R_SHIFT expr 																	{$$ = new_binary_sql_expr(SQL_RSHIFT, $1, $3);}

			| expr CONCAT expr 																		{$$ = new_binary_sql_expr(SQL_CONCAT, $1, $3);}

			| func_expr																				{$$ = $1;}

			| CAST OPEN_BRACKET expr AS type CLOSE_BRACKET 											{$$ = new_cast_sql_expr($3, $5);}

			| sub_query_expr 																		{$$ = $1;}

			| EXISTS OPEN_BRACKET dql_query CLOSE_BRACKET 											{$$ = new_sub_query_sql_expr(SQL_EXISTS, $3);}

			| CASE      when_then_lists else_opt END 												{$$ = new_case_sql_expr(NULL, $2[0], $2[1], $3);}
			| CASE expr when_then_lists else_opt END 												{$$ = new_case_sql_expr($2, $3[0], $3[1], $4);}

when_then_lists :
			WHEN expr THEN expr 						{initialize_expr_list(&($$[0])); initialize_expr_list(&($$[1])); insert_in_expr_list(&($$[0]), $2); insert_in_expr_list(&($$[1]), $4);}
			| when_then_lists WHEN expr THEN expr 		{insert_in_expr_list(&($1[0]), $3); insert_in_expr_list(&($1[1]), $5); $$[0] = $1[0]; $$[1] = $1[1];}

else_opt :
								{$$ = NULL;}
			| ELSE expr 		{$$ = $2;}

cmp_rhs_quantifier :
			ANY 					{$$ = SQL_CMP_ANY;}
			| ALL 					{$$ = SQL_CMP_ALL;}

bool_literal:
			TRUE				{$$ = new_const_non_valued_sql_expr(SQL_TRUE);}
			| FALSE				{$$ = new_const_non_valued_sql_expr(SQL_FALSE);}
			| _NULL_			{$$ = new_const_non_valued_sql_expr(SQL_NULL);}
			| UNKNOWN			{$$ = new_const_non_valued_sql_expr(SQL_UNKNOWN);}

aggregate_distinct_opt :
												{$$ = SQL_RESULT_SET_ALL;}
						| ALL 					{$$ = SQL_RESULT_SET_ALL;}
						| DISTINCT 				{$$ = SQL_RESULT_SET_DISTINCT;}

func_expr :
			IDENTIFIER OPEN_BRACKET aggregate_distinct_opt expr_list CLOSE_BRACKET					{$$ = new_func_sql_expr($1, $3, $4);}
			| IDENTIFIER OPEN_BRACKET CLOSE_BRACKET													{arraylist empty_params; initialize_arraylist(&empty_params, 0); $$ = new_func_sql_expr($1, SQL_RESULT_SET_ALL, empty_params);}

sub_query_expr :
			dql_query 															{$$ = new_sub_query_sql_expr(SQL_SUB_QUERY, $1);}

expr_list :
			expr 								{initialize_expr_list(&($$)); insert_in_expr_list(&($$), $1);}
			| expr_list COMMA expr 				{insert_in_expr_list(&($1), $3); $$ = $1;}

type :
		type_name with_or_without_timezone																	{$$ = new_sql_type($1); $$->with_time_zone = $2;}
		| type_name OPEN_BRACKET integer_list CLOSE_BRACKET with_or_without_timezone						{$$ = new_sql_type($1); $$->spec_size = $3[0]; memcpy($$->spec, &($3[1]), sizeof(int64_t) * $3[0]); $$->with_time_zone = $5;}
		| IDENTIFIER 																						{$$ = new_sql_type(SQL_CUSTOM_TYPE); $$->custom_type_name = $1;}
		| type_name with_or_without_timezone ARRAY dims_list												{$$ = new_sql_type($1); $$->with_time_zone = $2; $$->for_array = 1; $$->array_dims_size = $4[0]; memcpy($$->array_dims, &($4[1]), sizeof(int64_t) * $4[0]);}
		| type_name OPEN_BRACKET integer_list CLOSE_BRACKET with_or_without_timezone ARRAY dims_list		{$$ = new_sql_type($1); $$->spec_size = $3[0]; memcpy($$->spec, &($3[1]), sizeof(int64_t) * $3[0]); $$->with_time_zone = $5; $$->for_array = 1; $$->array_dims_size = $7[0]; memcpy($$->array_dims, &($7[1]), sizeof(int64_t) * $7[0]);}
		| IDENTIFIER ARRAY dims_list 																		{$$ = new_sql_type(SQL_CUSTOM_TYPE); $$->custom_type_name = $1; $$->for_array = 1; $$->array_dims_size = $3[0]; memcpy($$->array_dims, &($3[1]), sizeof(int64_t) * $3[0]);}

dims_list :
																					{$$[0] = 0;}
			| OPEN_SQUARE_BRACKET CLOSE_SQUARE_BRACKET 								{$$[0] = 0; $$[++$$[0]] = -1;}
			| OPEN_SQUARE_BRACKET integer CLOSE_SQUARE_BRACKET 						{$$[0] = 0; $$[++$$[0]] = $2;}
			| dims_list OPEN_SQUARE_BRACKET CLOSE_SQUARE_BRACKET 					{{if($1[0] == (sizeof($1)/sizeof(int64_t))-1){YYABORT;}} $1[++$1[0]] = -1; memcpy($$, $1, sizeof($$));}
			| dims_list OPEN_SQUARE_BRACKET integer CLOSE_SQUARE_BRACKET 			{{if($1[0] == (sizeof($1)/sizeof(int64_t))-1){YYABORT;}} $1[++$1[0]] = $3; memcpy($$, $1, sizeof($$));}

type_name : 	BOOL 					{$$ = SQL_BOOL;}
				| BIT 					{$$ = SQL_BIT;}
				| SMALLINT 				{$$ = SQL_SMALLINT;}
				| INT 					{$$ = SQL_INT;}
				| BIGINT 				{$$ = SQL_BIGINT;}
				| REAL 					{$$ = SQL_REAL;}
				| DOUBLE 				{$$ = SQL_DOUBLE;}
				| FLOAT 				{$$ = SQL_FLOAT;}
				| DECIMAL 				{$$ = SQL_DECIMAL;}
				| NUMERIC 				{$$ = SQL_NUMERIC;}
				| TEXT 					{$$ = SQL_TEXT;}
				| CHAR 					{$$ = SQL_CHAR;}
				| VARCHAR 				{$$ = SQL_VARCHAR;}
				| STRING_TYPE_NAME 		{$$ = SQL_STRING;}
				| CLOB 					{$$ = SQL_CLOB;}
				| BLOB 					{$$ = SQL_BLOB;}
				| BINARY 				{$$ = SQL_BINARY;}
				| DATE 					{$$ = SQL_DATE;}
				| TIME 					{$$ = SQL_TIME;}
				| TIMESTAMP 			{$$ = SQL_TIMESTAMP;}

integer_list :
				integer 						{$$[0] = 0; $$[++$$[0]] = $1;}
				| integer_list COMMA integer 	{{if($1[0] == (sizeof($1)/sizeof(int64_t))-1){YYABORT;}} $1[++$1[0]] = $3; memcpy($$, $1, sizeof($$));}

integer : INTEGER  			{unsigned long long int res = 0; get_unsigned_long_long_int_from_dstring(&($1), 10, &res); $$ = res; deinit_dstring(&($1));}

with_or_without_timezone : 										{$$ = 0;}
									| WITH TIME ZONE 			{$$ = 1;}
									| WITHOUT TIME ZONE 		{$$ = 0;}

%%

/* Error handling */
int sqlerror(void *scanner, struct sql** sql_ast, const char *msg) {
	if((*sql_ast)) // there could be a partial tree, so we free it before reporting the error, this is required because our root has no rule
		delete_sql((*sql_ast));
	(*sql_ast) = NULL;
	fprintf(stderr, "Error: %s\n", msg);
	return 0;
}