/* Adds setenforce and selinuxfs access for su to a compiled SELinux policy.
 * Host tool for n3_selinux_policy.py. Build: cc -O2 -o n3_selinux_policy n3_selinux_policy.c -l:libsepol.a */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sepol/policydb/policydb.h>
#include <sepol/policydb/avtab.h>

static void rd(const char *f, policydb_t *p) {
    FILE *fp = fopen(f, "rb"); struct policy_file pf; policy_file_init(&pf);
    pf.type = PF_USE_STDIO; pf.fp = fp;
    if (!fp || policydb_init(p) || policydb_read(p, &pf, 0)) { fprintf(stderr, "cannot read %s\n", f); exit(1); }
    fclose(fp);
}
static uint32_t perm(class_datum_t *c, const char *n) {
    perm_datum_t *d = hashtab_search(c->permissions.table, (hashtab_key_t)n);
    if (!d && c->comdatum) d = hashtab_search(c->comdatum->permissions.table, (hashtab_key_t)n);
    if (!d) { fprintf(stderr, "no perm %s\n", n); exit(1); }
    return 1u << (d->s.value - 1);
}
static void allow(policydb_t *p, const char *s, const char *t, const char *cl, const char **perms) {
    type_datum_t *sd = hashtab_search(p->p_types.table, (hashtab_key_t)s), *td = hashtab_search(p->p_types.table, (hashtab_key_t)t);
    class_datum_t *cd = hashtab_search(p->p_classes.table, (hashtab_key_t)cl);
    if (!sd || !td || !cd) { fprintf(stderr, "no type/class %s %s %s\n", s, t, cl); exit(1); }
    avtab_key_t k = { sd->s.value, td->s.value, cd->s.value, AVTAB_ALLOWED };
    uint32_t m = 0; for (; *perms; perms++) m |= perm(cd, *perms);
    avtab_datum_t *d = avtab_search(&p->te_avtab, &k);
    if (d) d->data |= m;
    else { avtab_datum_t n = { m, NULL }; if (avtab_insert(&p->te_avtab, &k, &n)) exit(1); }
}
int main(int c, char **v) {
    policydb_t p;
    if (c != 3) { fprintf(stderr, "usage: n3_selinux_policy IN OUT\n"); return 2; }
    rd(v[1], &p);
    const char *se[] = {"setenforce", NULL}, *f[] = {"open", "read", "write", "getattr", NULL}, *d[] = {"search", "read", "open", "getattr", NULL};
    allow(&p, "su", "kernel", "security", se);
    allow(&p, "su", "selinuxfs", "file", f);
    allow(&p, "su", "selinuxfs", "dir", d);
    FILE *o = fopen(v[2], "wb"); struct policy_file pf; policy_file_init(&pf); pf.type = PF_USE_STDIO; pf.fp = o;
    if (!o || policydb_write(&p, &pf) || fclose(o)) { fprintf(stderr, "write failed\n"); return 1; }
    return 0;
}
