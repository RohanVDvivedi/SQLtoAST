#include<sqltoast/sql_logical_plan.h>

/*
	logical order of the sql clauses

	FROM
	JOIN
	WHERE
	PROJECTION (partial un aggregated)
	GROUP BY / AGGREGATION
	HAVING
	PROJECTION (SELECT)
	DISTINCT
	UNION/INTERSECT/EXCEPT
	ORDER BY
	OFFSET
	LIMIT
*/

#include<sqltoast/sql_expression_iter.h>
#include<sqltoast/sql_expression_clone.h>

#include<stdlib.h>
