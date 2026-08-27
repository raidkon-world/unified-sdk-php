#ifndef RAIDKON_UFSR_BINDINGS_HELPERS_H
#define RAIDKON_UFSR_BINDINGS_HELPERS_H

#include "ufsr_internal.h"

extern zend_class_entry *raidkon_ufsr_page_view_ce;
extern zend_class_entry *raidkon_ufsr_child_record_ce;
extern zend_class_entry *raidkon_ufsr_resolved_entry_ce;
extern zend_class_entry *raidkon_ufsr_payload_plan_ce;
extern zend_class_entry *raidkon_ufsr_directory_header_ce;
extern zend_class_entry *raidkon_ufsr_index_header_ce;
extern zend_class_entry *raidkon_ufsr_index_record_ce;
extern zend_class_entry *raidkon_ufsr_pack_session_ce;

raidkon_ufsr_image_object *raidkon_ufsr_bindings_image(zval *zv);
bool raidkon_ufsr_bindings_clusters(zval *zv, raidkon_ufsr_clusters_t *out);
bool raidkon_ufsr_bindings_superblock(zval *zv, raidkon_ufsr_superblock_t *out);
zval *raidkon_ufsr_bindings_page_view_to_zval(const raidkon_ufsr_page_view_t *page, zval *out);
zval *raidkon_ufsr_bindings_child_to_zval(const raidkon_ufsr_child_record_t *child, zval *out);
zval *raidkon_ufsr_bindings_resolved_to_zval(const raidkon_ufsr_resolved_entry_t *entry, zval *out);
zval *raidkon_ufsr_bindings_payload_plan_to_zval(const raidkon_ufsr_payload_plan_t *plan, int page_type, zval *out);
zval *raidkon_ufsr_bindings_directory_header_to_zval(const raidkon_ufsr_directory_header_t *hdr, zval *out);
zval *raidkon_ufsr_bindings_index_header_to_zval(const raidkon_ufsr_index_header_t *hdr, zval *out);
zval *raidkon_ufsr_bindings_index_record_to_zval(const raidkon_ufsr_index_record_t *rec, zval *out);

raidkon_ufsr_pack_session_object *raidkon_ufsr_pack_session_alloc(bool active);
void raidkon_ufsr_pack_session_release(raidkon_ufsr_pack_session_object *session);
int raidkon_ufsr_pack_session_staged_path_compare(const void *a, const void *b);

#endif
