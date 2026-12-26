gcc ./test.c -o test.out -lsqltoast -lcutlery
gcc ./test_eval_expr.c -o eval.out -lsqltoast -lcutlery -lm
gcc ./test_plan.c -o plan.out -lsqltoast -lcutlery -lm