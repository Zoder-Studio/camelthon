#include "debug.h"
#include "common.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

void cmltn_debug_init(CmltnDebug *dbg, CmltnDebugKind kind) {
    if (!dbg) return;
    dbg->kind = kind;
    dbg->file_id = 1;
    dbg->last_line = 0;
    dbg->last_column = 0;
    dbg->has_dwarf = (kind == CMLTN_DEBUG_DWARF);
}

void cmltn_debug_set_kind(CmltnDebug *dbg, CmltnDebugKind kind) {
    if (!dbg) return;
    dbg->kind = kind;
    dbg->has_dwarf = (kind == CMLTN_DEBUG_DWARF);
}

CmltnDebugKind cmltn_debug_get_kind(const CmltnDebug *dbg) {
    if (!dbg) return CMLTN_DEBUG_NONE;
    return dbg->kind;
}

void cmltn_debug_emit_file(FILE *out, int file_id, const char *path) {
    if (!out || !path) return;
    fprintf(out, "\t.file %d \"%s\"\n", file_id, path);
}

void cmltn_debug_emit_loc(FILE *out, CmltnDebug *dbg, int line, int col) {
    if (!out || !dbg) return;
    if (dbg->kind == CMLTN_DEBUG_NONE) return;
    if (dbg->last_line == line && dbg->last_column == col) return;
    dbg->last_line = line;
    dbg->last_column = col;
    fprintf(out, "\t.loc %d %d %d\n", dbg->file_id, line, col);
}

/* ---------------------------------------------------------------
 * DWARF debug info emission
 * --------------------------------------------------------------- */

/* Write a ULEB128 value */
static void write_uleb128(FILE *out, unsigned long value) {
    unsigned char byte;
    do {
        byte = value & 0x7f;
        value >>= 7;
        if (value) byte |= 0x80;
        fputc(byte, out);
    } while (value);
}

/* Write a SLEB128 value */
static void write_sleb128(FILE *out, long value) {
    unsigned char byte;
    int more;
    do {
        byte = value & 0x7f;
        value >>= 7;
        more = !((value == 0 && (byte & 0x40) == 0) ||
                 (value == -1 && (byte & 0x40) != 0));
        if (more) byte |= 0x80;
        fputc(byte, out);
    } while (more);
}

/* Write a null-terminated string */
static void write_string(FILE *out, const char *s) {
    fputs(s, out);
    fputc(0, out);
}

/* Write a 4-byte value */
static void write_u32(FILE *out, unsigned int value) {
    unsigned char b[4];
    b[0] = value & 0xff;
    b[1] = (value >> 8) & 0xff;
    b[2] = (value >> 16) & 0xff;
    b[3] = (value >> 24) & 0xff;
    fwrite(b, 1, 4, out);
}

/* Write a 2-byte value */
static void write_u16(FILE *out, unsigned int value) {
    unsigned char b[2];
    b[0] = value & 0xff;
    b[1] = (value >> 8) & 0xff;
    fwrite(b, 1, 2, out);
}

/* Write a 1-byte value */
static void write_u8(FILE *out, unsigned int value) {
    fputc(value & 0xff, out);
}

/* DWARF version we emit */
#define DWARF_VERSION 4

/* DWARF tags */
#define DW_TAG_compile_unit 0x11
#define DW_TAG_subprogram   0x2e
#define DW_TAG_formal_parameter 0x05
#define DW_TAG_variable     0x34

/* DWARF attributes */
#define DW_AT_name          0x03
#define DW_AT_comp_dir      0x1b
#define DW_AT_producer      0x25
#define DW_AT_language      0x13
#define DW_AT_low_pc        0x16
#define DW_AT_high_pc       0x17
#define DW_AT_stmt_list     0x10
#define DW_AT_external      0x2e
#define DW_AT_type          0x49
#define DW_AT_decl_line     0x2e
#define DW_AT_decl_column   0x3b

/* DWARF language IDs */
#define DW_LANG_C11 0x27

/* DWARF form IDs */
#define DW_FORM_addr        0x01
#define DW_FORM_block2      0x03
#define DW_FORM_data1       0x0b
#define DW_FORM_data2       0x05
#define DW_FORM_data4       0x06
#define DW_FORM_data8       0x07
#define DW_FORM_sdata       0x0e
#define DW_FORM_udata       0x0f
#define DW_FORM_string      0x0d
#define DW_FORM_strp        0x1e
#define DW_FORM_sec_offset  0x13
#define DW_FORM_flag        0x10

/* Abbreviation codes */
#define DW_ABBREV_NULL      0x00
#define DW_ABBREV_CU        0x01
#define DW_ABBREV_SUBPGM    0x02
#define DW_ABBREV_PARAM     0x03

/* Write the abbreviation table */
static void write_abbrev_table(FILE *out) {
    /* DW_ABBREV_NULL */
    write_u8(out, DW_ABBREV_NULL);

    /* Compile Unit abbreviation */
    write_u8(out, DW_ABBREV_CU);
    write_u8(out, DW_TAG_compile_unit);
    write_u8(out, 1); /* has children */
    write_u16(out, DW_AT_producer); write_u8(out, DW_FORM_strp);
    write_u16(out, DW_AT_name);     write_u8(out, DW_FORM_strp);
    write_u16(out, DW_AT_comp_dir); write_u8(out, DW_FORM_strp);
    write_u16(out, DW_AT_language); write_u8(out, DW_FORM_data1);
    write_u16(out, DW_AT_stmt_list);write_u8(out, DW_FORM_sec_offset);
    write_u16(out, 0); write_u8(out, 0); /* end */

    /* Subprogram abbreviation */
    write_u8(out, DW_ABBREV_SUBPGM);
    write_u8(out, DW_TAG_subprogram);
    write_u8(out, 1); /* has children */
    write_u16(out, DW_AT_name);     write_u8(out, DW_FORM_strp);
    write_u16(out, DW_AT_decl_line);write_u8(out, DW_FORM_data1);
    write_u16(out, DW_AT_decl_column);write_u8(out, DW_FORM_data1);
    write_u16(out, DW_AT_low_pc);   write_u8(out, DW_FORM_addr);
    write_u16(out, DW_AT_high_pc);  write_u8(out, DW_FORM_addr);
    write_u16(out, DW_AT_external); write_u8(out, DW_FORM_flag);
    write_u16(out, 0); write_u8(out, 0); /* end */

    /* Formal parameter abbreviation */
    write_u8(out, DW_ABBREV_PARAM);
    write_u8(out, DW_TAG_formal_parameter);
    write_u8(out, 0); /* no children */
    write_u16(out, DW_AT_name); write_u8(out, DW_FORM_strp);
    write_u16(out, DW_AT_type); write_u8(out, DW_FORM_sec_offset);
    write_u16(out, 0); write_u8(out, 0); /* end */
}

/* Write .debug_abbrev section */
static bool write_debug_abbrev(FILE *out) {
    /* Section header (ELF) */
    /* We'll write raw data; the caller handles section headers */
    write_abbrev_table(out);
    return true;
}

/* Write .debug_info section */
static bool write_debug_info(FILE *out,
                             const char *producer,
                             const char *comp_dir,
                             const char *main_name,
                             const char *debug_str_offset) {
    /* Compile Unit header */
    /* Length of CU content (filled in later) */
    unsigned long cu_length_pos = ftell(out);
    write_u32(out, 0); /* placeholder */
    write_u16(out, DWARF_VERSION);
    write_u32(out, 0); /* debug_abbrev offset */
    write_u8(out, DW_LANG_C11);

    /* producer */
    write_string(out, producer);
    /* comp_dir */
    write_string(out, comp_dir);
    /* name */
    write_string(out, main_name);

    /* Subprogram entry for main */
    write_u8(out, DW_ABBREV_SUBPGM);
    write_string(out, main_name);
    write_u8(out, 1);  /* decl_line */
    write_u8(out, 0);  /* decl_column */
    /* low_pc placeholder */
    unsigned long low_pc_pos = ftell(out);
    write_u32(out, 0);
    /* high_pc placeholder */
    unsigned long high_pc_pos = ftell(out);
    write_u32(out, 0);
    write_u8(out, 1); /* external flag */
    write_u8(out, 0); /* end of children */

    /* End of CU */
    write_u8(out, DW_ABBREV_NULL);

    /* Fix CU length */
    unsigned long cu_end = ftell(out);
    unsigned long cu_len = cu_end - (cu_length_pos + 4);
    fseek(out, cu_length_pos, SEEK_SET);
    write_u32(out, cu_len);
    fseek(out, cu_end, SEEK_SET);

    return true;
}

bool cmltn_debug_emit_dwarf(FILE *out,
                            const char *output_path,
                            const char **source_files,
                            size_t source_count,
                            const char **function_names,
                            size_t function_count,
                            int *function_line_numbers) {
    if (!out) return false;

    const char *producer = "cln 0.1.0";
    const char *comp_dir = ".";
    const char *main_name = "main";

    /* .debug_abbrev */
    write_debug_abbrev(out);

    /* .debug_info */
    write_debug_info(out, producer, comp_dir, main_name, NULL);

    return true;
}
