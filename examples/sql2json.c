// Simple CLI tool to parse SQL and output JSON
// Compile: cc -I../ -L../ sql2json.c -lpg_query -o sql2json
// Usage:   ./sql2json "SELECT * FROM users"
//          echo "SELECT 1" | ./sql2json
//          ./sql2json  (interactive mode, end with empty line)

#include <pg_query.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int parse_and_print(const char *sql) {
    PgQueryParseResult result = pg_query_parse(sql);

    if (result.error) {
        fprintf(stderr, "Parse error: %s at position %d\n",
                result.error->message, result.error->cursorpos);
        pg_query_free_parse_result(result);
        return 1;
    }

    printf("%s\n", result.parse_tree);
    pg_query_free_parse_result(result);
    return 0;
}

int main(int argc, char *argv[]) {
    if (argc > 1) {
        // Read from command line argument
        return parse_and_print(argv[1]);
    }

    char buffer[1024 * 1024]; // 1MB buffer
    size_t total = 0;

    if (isatty(fileno(stdin))) {
        // Interactive mode: read lines until empty line
        fprintf(stderr, "Enter SQL (end with empty line or Ctrl+D):\n");

        char line[4096];
        while (fgets(line, sizeof(line), stdin) != NULL) {
            size_t len = strlen(line);

            // Empty line (just newline) ends input
            if (len == 1 && line[0] == '\n') {
                break;
            }

            // Append to buffer
            if (total + len < sizeof(buffer) - 1) {
                memcpy(buffer + total, line, len);
                total += len;
            }
        }
    } else {
        // Pipe/redirect mode: read all at once
        size_t n;
        while ((n = fread(buffer + total, 1, sizeof(buffer) - total - 1, stdin)) > 0) {
            total += n;
            if (total >= sizeof(buffer) - 1) break;
        }
    }

    buffer[total] = '\0';

    // Trim trailing whitespace
    while (total > 0 && (buffer[total-1] == '\n' || buffer[total-1] == ' ')) {
        buffer[--total] = '\0';
    }

    if (total == 0) {
        fprintf(stderr, "Usage: %s \"SQL statement\"\n", argv[0]);
        fprintf(stderr, "   or: echo \"SQL\" | %s\n", argv[0]);
        fprintf(stderr, "   or: %s  (interactive, end with empty line)\n", argv[0]);
        return 1;
    }

    return parse_and_print(buffer);
}
