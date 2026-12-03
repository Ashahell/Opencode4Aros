/* oc_form.h - the rules of a server form (Form.Info) without any UI: which fields show,
 * their starting values, checking an answer, and the answer the server gets.
 *
 * Field types: string, number, integer, boolean, multiselect, external (a link the user
 * opens; never part of the answer). A field shows unless it is hidden or one of its `when`
 * conditions ({key, op eq|neq, value}) fails against the current answer. Only shown fields
 * are checked and sent. */
#ifndef OC_FORM_H
#define OC_FORM_H

#include <jansson.h>
#include <stddef.h>

/* New reference: key -> default value for every field that has one. */
json_t *oc_form_defaults(const json_t *form);
/* 1 when field i shows for this answer. */
int     oc_form_shown(const json_t *form, const json_t *answer, size_t i);
/* 0 when the answer may be sent; else -1 and a message naming the field. */
int     oc_form_check(const json_t *form, const json_t *answer, char *err, size_t n);
/* New reference: {"answer": {...}} with only the shown, answered, non-external fields. */
json_t *oc_form_reply(const json_t *form, const json_t *answer);

/* Text entry helpers for string, number and integer fields: the value for `text`, or NULL
 * when it does not parse (new reference). Empty text gives NULL with *empty set. */
json_t *oc_form_parse(const json_t *field, const char *text, int *empty);

#endif
