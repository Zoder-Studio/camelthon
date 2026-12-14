#include "../include/fmt.h"
#include "../include/common.h"
#include <sys/stat.h>

// Formats a Camelthon source file by normalizing indentation to 4-space levels
// based on brace nesting, stripping trailing whitespace, and preserving
// string contents (including multiline strings) and comments verbatim.
void fmt_format_file(const char *filename) {
    char *src = read_file_to_string(filename);
    if (!src) {
        fatal_error("Cannot open file for formatting: %s", filename);
    }

    size_t len = strlen(src);
    char *out = malloc(len * 2 + 4);
    size_t out_len = 0;

    int brace_depth = 0;
    bool in_string = false;
    bool in_comment = false;
    bool at_line_start = true;
    bool line_has_content = false;
    bool suppress_next_newline = false;
    bool line_started_in_string = false;

    // We buffer the current line's content (after leading whitespace handling)
    char line_buf[8192];
    size_t lb_len = 0;

    size_t i = 0;
    #define FLUSH_LINE() do { \
        if (line_has_content || in_string) { \
            if (!line_started_in_string) { \
                for (int d = 0; d < brace_depth && d < 64; d++) { \
                    out[out_len++]=' ';out[out_len++]=' ';out[out_len++]=' ';out[out_len++]=' '; \
                } \
            } \
            memcpy(out + out_len, line_buf, lb_len); \
            out_len += lb_len; \
        } \
        if (i < len || out_len == 0 || out[out_len-1] != '\n') { out[out_len++]='\n'; } \
        lb_len = 0; line_has_content = false; at_line_start = true; in_comment = false; \
        line_started_in_string = in_string; \
    } while(0)

    while (i < len) {
        char c = src[i];

        if (c == '\n') {
            if (suppress_next_newline) { suppress_next_newline = false; i++; continue; }
            FLUSH_LINE();
            i++;
            continue;
        }

        if (at_line_start && !in_string) {
            // skip leading whitespace; indentation is regenerated from brace depth
            if (c == ' ' || c == '\t' || c == '\r') { i++; continue; }
            at_line_start = false;
        }

        if (in_string) {
            if (lb_len + 4 >= sizeof(line_buf)) { /* extremely long line: flush raw */ }
            if (lb_len + 1 < sizeof(line_buf)) line_buf[lb_len++] = c;
            if (c == '\\') {
                if (i + 1 < len && lb_len + 1 < sizeof(line_buf)) { line_buf[lb_len++] = src[++i]; }
                i++;
                continue;
            }
            if (c == '"') in_string = false;
            i++;
            continue;
        }

        if (in_comment) {
            if (lb_len + 1 < sizeof(line_buf)) line_buf[lb_len++] = c;
            i++;
            continue;
        }

        if (c == '#') {
            in_comment = true;
            line_has_content = true;
            if (lb_len + 1 < sizeof(line_buf)) line_buf[lb_len++] = c;
            i++;
            continue;
        }

        if (c == '"') {
            in_string = true;
            line_has_content = true;
            if (lb_len + 1 < sizeof(line_buf)) line_buf[lb_len++] = c;
            i++;
            continue;
        }

        if (c == '{') {
            line_has_content = true;
            if (lb_len + 1 < sizeof(line_buf)) line_buf[lb_len++] = c;
            i++;
            // flush line right after opening brace to force newline
            FLUSH_LINE();
            if (i < len && src[i] == '\n') suppress_next_newline = true;
            brace_depth++;
            continue;
        }

        if (c == '}') {
            // closing brace dedents
            if (brace_depth > 0) brace_depth--;
            // If current line only has whitespace so far, this brace starts the line
            line_has_content = true;
            if (lb_len + 1 < sizeof(line_buf)) line_buf[lb_len++] = c;
            i++;
            continue;
        }

        if (c == '\r') { i++; continue; }

        if (c == ' ' || c == '\t') {
            // collapse runs of spaces inside a line to a single space
            if (lb_len > 0 && line_buf[lb_len-1] != ' ' && line_buf[lb_len-1] != '\t') {
                if (lb_len + 1 < sizeof(line_buf)) line_buf[lb_len++] = ' ';
            }
            i++;
            continue;
        }

        line_has_content = true;
        if (lb_len + 1 < sizeof(line_buf)) line_buf[lb_len++] = c;
        i++;
    }

    if (lb_len > 0 || line_has_content || in_string) {
        // Flush final line without the extra trailing newline condition
        if (!line_started_in_string) {
            for (int d = 0; d < brace_depth && d < 64; d++) {
                out[out_len++]=' ';out[out_len++]=' ';out[out_len++]=' ';out[out_len++]=' ';
            }
        }
        memcpy(out + out_len, line_buf, lb_len);
        out_len += lb_len;
        out[out_len++] = '\n';
    }

    // Trim trailing whitespace at very end
    while (out_len > 0 && (out[out_len-1] == '\n')) {
        // Keep a single trailing newline
        if (out_len > 1 && out[out_len-2] == '\n') out_len--;
        else break;
    }

    FILE *f = fopen(filename, "wb");
    if (!f) fatal_error("Cannot write formatted file: %s", filename);
    fwrite(out, 1, out_len, f);
    fclose(f);

    free(out);
    free(src);
    printf("Formatted %s\n", filename);
    #undef FLUSH_LINE
}
