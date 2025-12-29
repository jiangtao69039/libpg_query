#include <stdio.h>
#include <pg_query.h>

int main() {
    const char *input = "CREATE OR REPLACE FUNCTION public.test_fn(some_in TEXT) RETURNS TEXT LANGUAGE sql IMMUTABLE STRICT BEGIN ATOMIC SELECT $1 || 'foo'; END; SELECT 2";

    printf("Input: %s\n\n", input);

    PgQuerySplitResult result = pg_query_split_with_scanner(input);

    if (result.error) {
        printf("Error: %s\n", result.error->message);
        pg_query_free_split_result(result);
        return 1;
    }

    printf("Found %d statements:\n", result.n_stmts);
    for (int i = 0; i < result.n_stmts; i++) {
        int loc = result.stmts[i]->stmt_location;
        int len = result.stmts[i]->stmt_len;
        printf("  [%d] location=%d, length=%d, content=\"%.*s\"\n",
               i, loc, len, len, input + loc);
    }

    pg_query_free_split_result(result);
    pg_query_exit();

    return 0;
}
