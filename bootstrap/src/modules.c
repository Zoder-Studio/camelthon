#include "../include/modules.h"
#include "../include/config_parser.h"
#include <sys/stat.h>
#include <sys/types.h>
#include <dirent.h>
#include <errno.h>
#include <unistd.h>

#define MANIFEST_FILE ".cmlmod"
#define LOCK_FILE ".cmlmod.lock"
#define PACKAGES_DIR "packages"
#define DEFAULT_VERSION "0.1.0"

// ---------------------------------------------------------------------------
// Minimal SHA-256 implementation for integrity hashes
// ---------------------------------------------------------------------------
typedef struct {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t data[64];
    uint32_t datalen;
} SHA256_CTX;

static const uint32_t sha256_k[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};

#define ROTRIGHT(a,b) (((a) >> (b)) | ((a) << (32-(b))))
#define CH(x,y,z) (((x) & (y)) ^ (~(x) & (z)))
#define MAJ(x,y,z) (((x) & (y)) ^ ((x) & (z)) ^ ((y) & (z)))
#define EP0(x) (ROTRIGHT(x,2) ^ ROTRIGHT(x,13) ^ ROTRIGHT(x,22))
#define EP1(x) (ROTRIGHT(x,6) ^ ROTRIGHT(x,11) ^ ROTRIGHT(x,25))
#define SIG0(x) (ROTRIGHT(x,7) ^ ROTRIGHT(x,18) ^ ((x) >> 3))
#define SIG1(x) (ROTRIGHT(x,17) ^ ROTRIGHT(x,19) ^ ((x) >> 10))

static void sha256_transform(SHA256_CTX *ctx, const uint8_t data[]) {
    uint32_t a,b,c,d,e,f,g,h,i,j,t1,t2,m[64];
    for (i=0,j=0;i<16;++i,j+=4)
        m[i]=(data[j]<<24)|(data[j+1]<<16)|(data[j+2]<<8)|(data[j+3]);
    for (;i<64;++i)
        m[i]=SIG1(m[i-2])+m[i-7]+SIG0(m[i-15])+m[i-16];
    a=ctx->state[0];b=ctx->state[1];c=ctx->state[2];d=ctx->state[3];
    e=ctx->state[4];f=ctx->state[5];g=ctx->state[6];h=ctx->state[7];
    for (i=0;i<64;++i) {
        t1=h+EP1(e)+CH(e,f,g)+sha256_k[i]+m[i];
        t2=EP0(a)+MAJ(a,b,c);
        h=g;g=f;f=e;e=d+t1;d=c;c=b;b=a;a=t1+t2;
    }
    ctx->state[0]+=a;ctx->state[1]+=b;ctx->state[2]+=c;ctx->state[3]+=d;
    ctx->state[4]+=e;ctx->state[5]+=f;ctx->state[6]+=g;ctx->state[7]+=h;
}

static void sha256_init(SHA256_CTX *ctx) {
    ctx->datalen=0;ctx->bitlen=0;
    ctx->state[0]=0x6a09e667;ctx->state[1]=0xbb67ae85;
    ctx->state[2]=0x3c6ef372;ctx->state[3]=0xa54ff53a;
    ctx->state[4]=0x510e527f;ctx->state[5]=0x9b05688c;
    ctx->state[6]=0x1f83d9ab;ctx->state[7]=0x5be0cd19;
}

static void sha256_update(SHA256_CTX *ctx, const uint8_t *data, size_t len) {
    for (size_t i=0;i<len;++i) {
        ctx->data[ctx->datalen++]=data[i];
        if (ctx->datalen==64) { sha256_transform(ctx,ctx->data);ctx->bitlen+=512;ctx->datalen=0; }
    }
}

static void sha256_final(SHA256_CTX *ctx, uint8_t hash[32]) {
    uint32_t i=ctx->datalen;
    if (ctx->datalen<56) { ctx->data[i++]=0x80; while(i<56)ctx->data[i++]=0x00; }
    else { ctx->data[i++]=0x80; while(i<64)ctx->data[i++]=0x00; sha256_transform(ctx,ctx->data); memset(ctx->data,0,56); }
    ctx->bitlen+=ctx->datalen*8;
    ctx->data[63]=ctx->bitlen;ctx->data[62]=ctx->bitlen>>8;ctx->data[61]=ctx->bitlen>>16;ctx->data[60]=ctx->bitlen>>24;
    ctx->data[59]=ctx->bitlen>>32;ctx->data[58]=ctx->bitlen>>40;ctx->data[57]=ctx->bitlen>>48;ctx->data[56]=ctx->bitlen>>56;
    sha256_transform(ctx,ctx->data);
    for (i=0;i<4;++i) {
        ctx->state[0]=ctx->state[0];
    }
    for (i=0;i<8;++i) {
        hash[i*4+0]=(ctx->state[i]>>24)&0xff;
        hash[i*4+1]=(ctx->state[i]>>16)&0xff;
        hash[i*4+2]=(ctx->state[i]>>8)&0xff;
        hash[i*4+3]=(ctx->state[i])&0xff;
    }
}

// ---------------------------------------------------------------------------
// Path helpers
// ---------------------------------------------------------------------------
static void ensure_dir(const char *path) {
    struct stat st;
    if (stat(path, &st) == 0) {
        if (!S_ISDIR(st.st_mode)) fatal_error("'%s' exists but is not a directory", path);
        return;
    }
    if (mkdir(path, 0755) != 0) {
        fatal_error("Failed to create directory '%s': %s", path, strerror(errno));
    }
}

static void ensure_dir_recursive(const char *path) {
    char tmp[1024];
    size_t len = strlen(path);
    if (len >= sizeof(tmp)) fatal_error("Path too long: %s", path);
    strcpy(tmp, path);
    if (tmp[len-1] == '/') tmp[len-1] = '\0';
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            ensure_dir(tmp);
            *p = '/';
        }
    }
    ensure_dir(tmp);
}

static char *registry_path(void) {
    const char *home = getenv("HOME");
    if (!home) home = ".";
    char *path = malloc(strlen(home) + 32);
    sprintf(path, "%s/.camelthon/registry", home);
    return path;
}

static char *pkg_registry_dir(const char *name, const char *version) {
    char *reg = registry_path();
    char *path = malloc(strlen(reg) + strlen(name) + strlen(version) + 8);
    sprintf(path, "%s/%s/%s", reg, name, version);
    free(reg);
    return path;
}

static char *pkg_install_dir(const char *name) {
    char *path = malloc(strlen(name) + 32);
    sprintf(path, "%s/%s", PACKAGES_DIR, name);
    return path;
}

// ---------------------------------------------------------------------------
// Manifest / lock handling
// ---------------------------------------------------------------------------
typedef struct {
    char *name;
    char *version;
} Dep;

typedef struct {
    Dep *deps;
    size_t count;
    size_t capacity;
} DepList;

static void deps_init(DepList *dl) { dl->deps=NULL; dl->count=0; dl->capacity=0; }

static int deps_find(DepList *dl, const char *name) {
    for (size_t i=0;i<dl->count;i++) if (strcmp(dl->deps[i].name,name)==0) return (int)i;
    return -1;
}

static void deps_add(DepList *dl, const char *name, const char *version) {
    if (dl->count+1 > dl->capacity) {
        dl->capacity = dl->capacity<4?4:dl->capacity*2;
        dl->deps = realloc(dl->deps, sizeof(Dep)*dl->capacity);
    }
    dl->deps[dl->count].name = strdup_safe(name);
    dl->deps[dl->count].version = strdup_safe(version);
    dl->count++;
}

static void deps_free(DepList *dl) {
    for (size_t i=0;i<dl->count;i++) { free(dl->deps[i].name); free(dl->deps[i].version); }
    free(dl->deps);
}

static bool read_manifest(DepList *dl) {
    deps_init(dl);
    char *content = read_file_to_string(MANIFEST_FILE);
    if (!content) return false;
    char *line = content;
    while (line && *line) {
        char *next = strchr(line, '\n');
        if (next) *next = '\0';
        char name[256], version[256];
        char *p = line;
        while (*p==' '||*p=='\t') p++;
        if (*p=='\0'||*p=='#') { line = next?next+1:NULL; continue; }
        if (sscanf(p, "%255s %255s", name, version) == 2) {
            deps_add(dl, name, version);
        } else if (sscanf(p, "%255s", name) == 1) {
            deps_add(dl, name, DEFAULT_VERSION);
        }
        line = next?next+1:NULL;
    }
    free(content);
    return true;
}

static void write_manifest(DepList *dl) {
    FILE *f = fopen(MANIFEST_FILE, "w");
    if (!f) fatal_error("Cannot write manifest '%s'", MANIFEST_FILE);
    fprintf(f, "# Camelthon module manifest\n");
    for (size_t i=0;i<dl->count;i++) {
        fprintf(f, "%s %s\n", dl->deps[i].name, dl->deps[i].version);
    }
    fclose(f);
}

// ---------------------------------------------------------------------------
// Directory hashing (for integrity) - hash of sorted file names + contents
// ---------------------------------------------------------------------------
static void hash_file_into(SHA256_CTX *ctx, const char *path) {
    char *data = read_file_to_string(path);
    if (!data) return;
    sha256_update(ctx, (const uint8_t*)path, strlen(path));
    sha256_update(ctx, (const uint8_t*)data, strlen(data));
    free(data);
}

static void hash_dir_recursive(SHA256_CTX *ctx, const char *path) {
    DIR *dir = opendir(path);
    if (!dir) return;
    // Collect entries, sort for determinism
    char *names[512];
    size_t count = 0;
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL && count < 512) {
        if (strcmp(ent->d_name,".")==0 || strcmp(ent->d_name,"..")==0) continue;
        names[count++] = strdup_safe(ent->d_name);
    }
    closedir(dir);
    // Simple insertion sort
    for (size_t i=1;i<count;i++) {
        char *key = names[i];
        size_t j = i;
        while (j>0 && strcmp(names[j-1],key)>0) { names[j]=names[j-1]; j--; }
        names[j]=key;
    }
    for (size_t i=0;i<count;i++) {
        char full[2048];
        snprintf(full, sizeof(full), "%s/%s", path, names[i]);
        struct stat st;
        if (stat(full, &st)==0) {
            if (S_ISDIR(st.st_mode)) {
                hash_dir_recursive(ctx, full);
            } else if (S_ISREG(st.st_mode)) {
                hash_file_into(ctx, full);
            }
        }
        free(names[i]);
    }
}

static void compute_dir_hash(const char *path, char out[65]) {
    SHA256_CTX ctx;
    sha256_init(&ctx);
    hash_dir_recursive(&ctx, path);
    uint8_t hash[32];
    sha256_final(&ctx, hash);
    static const char hex[] = "0123456789abcdef";
    for (int i=0;i<32;i++) { out[i*2]=hex[hash[i]>>4]; out[i*2+1]=hex[hash[i]&0xf]; }
    out[64]='\0';
}

// ---------------------------------------------------------------------------
// Recursive copy of a directory
// ---------------------------------------------------------------------------
static void copy_file(const char *src, const char *dst) {
    char *data = read_file_to_string(src);
    if (!data) return;
    FILE *f = fopen(dst, "wb");
    if (!f) { free(data); return; }
    fwrite(data, 1, strlen(data), f);
    fclose(f);
    free(data);
}

static void copy_dir_recursive(const char *src, const char *dst) {
    ensure_dir_recursive(dst);
    DIR *dir = opendir(src);
    if (!dir) return;
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL) {
        if (strcmp(ent->d_name,".")==0 || strcmp(ent->d_name,"..")==0) continue;
        char s[2048], d[2048];
        snprintf(s, sizeof(s), "%s/%s", src, ent->d_name);
        snprintf(d, sizeof(d), "%s/%s", dst, ent->d_name);
        struct stat st;
        if (stat(s, &st)==0) {
            if (S_ISDIR(st.st_mode)) copy_dir_recursive(s, d);
            else if (S_ISREG(st.st_mode)) copy_file(s, d);
        }
    }
    closedir(dir);
}

// ---------------------------------------------------------------------------
// Dependency resolution (with transitive deps, conflict & cycle detection)
// ---------------------------------------------------------------------------
typedef struct {
    DepList resolved;
    char **stack;
    size_t stack_count;
    size_t stack_capacity;
} Resolver;

static bool package_exists(const char *name, const char *version) {
    char *dir = pkg_registry_dir(name, version);
    struct stat st;
    bool ok = (stat(dir, &st)==0 && S_ISDIR(st.st_mode));
    free(dir);
    return ok;
}

static void resolver_push(Resolver *r, const char *name) {
    if (r->stack_count+1 > r->stack_capacity) {
        r->stack_capacity = r->stack_capacity<4?4:r->stack_capacity*2;
        r->stack = realloc(r->stack, sizeof(char*)*r->stack_capacity);
    }
    r->stack[r->stack_count++] = strdup_safe(name);
}

static bool resolver_in_stack(Resolver *r, const char *name) {
    for (size_t i=0;i<r->stack_count;i++) if (strcmp(r->stack[i],name)==0) return true;
    return false;
}

static void resolver_pop(Resolver *r) {
    if (r->stack_count>0) { free(r->stack[--r->stack_count]); }
}

static void resolve_dep(Resolver *r, const char *name, const char *version) {
    int existing = deps_find(&r->resolved, name);
    if (existing >= 0) {
        if (strcmp(r->resolved.deps[existing].version, version) != 0) {
            fatal_error("Dependency conflict: '%s' requested at both version %s and %s",
                        name, r->resolved.deps[existing].version, version);
        }
        return; // already resolved with same version
    }
    if (resolver_in_stack(r, name)) {
        fatal_error("Circular dependency detected involving module '%s'", name);
    }
    if (!package_exists(name, version)) {
        fatal_error("Local package '%s' version %s not found in registry.\n"
                    "Install it locally under ~/.camelthon/registry/%s/%s first.",
                    name, version, name, version);
    }
    resolver_push(r, name);
    deps_add(&r->resolved, name, version);

    // Load transitive deps from package metadata if present
    char *dir = pkg_registry_dir(name, version);
    char meta[2048];
    snprintf(meta, sizeof(meta), "%s/mod.cmlcfg", dir);
    char *content = read_file_to_string(meta);
    if (content) {
        ConfigFile *cfg = config_parse(content);
        if (cfg) {
            for (size_t i=0;i<cfg->count;i++) {
                if (strcmp(cfg->sections[i].name, "dependencies")==0) {
                    for (size_t j=0;j<cfg->sections[i].count;j++) {
                        resolve_dep(r, cfg->sections[i].items[j].key, cfg->sections[i].items[j].value);
                    }
                }
            }
            config_free(cfg);
        }
        free(content);
    }
    free(dir);
    resolver_pop(r);
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------
void mod_init(void) {
    // No global state needed; manifests are file-based.
}

void mod_list(void) {
    printf("Camelthon modules (manifest: %s)\n", MANIFEST_FILE);
    DepList dl;
    if (!read_manifest(&dl)) {
        printf("  (no manifest found; run 'cln init' or 'cln mod add <name>')\n");
        return;
    }
    if (dl.count == 0) {
        printf("  (no modules declared)\n");
    }
    for (size_t i=0;i<dl.count;i++) {
        char *dir = pkg_install_dir(dl.deps[i].name);
        struct stat st;
        bool installed = (stat(dir,&st)==0 && S_ISDIR(st.st_mode));
        printf("  %-20s %-10s %s\n", dl.deps[i].name, dl.deps[i].version,
               installed ? "[installed]" : "[not installed]");
        free(dir);
    }
    deps_free(&dl);
}

void mod_add(const char *module_name) {
    DepList dl;
    read_manifest(&dl);
    int idx = deps_find(&dl, module_name);
    if (idx >= 0) {
        printf("Module '%s' is already declared (version %s).\n", module_name, dl.deps[idx].version);
        deps_free(&dl);
        return;
    }
    deps_add(&dl, module_name, DEFAULT_VERSION);
    write_manifest(&dl);
    printf("Added module '%s' version %s to %s\n", module_name, DEFAULT_VERSION, MANIFEST_FILE);
    printf("Run 'cln mod install' to install it.\n");
    deps_free(&dl);
}

void mod_remove(const char *module_name) {
    DepList dl;
    if (!read_manifest(&dl)) {
        printf("No manifest found.\n");
        return;
    }
    int idx = deps_find(&dl, module_name);
    if (idx < 0) {
        printf("Module '%s' is not declared in manifest.\n", module_name);
        deps_free(&dl);
        return;
    }
    free(dl.deps[idx].name);
    free(dl.deps[idx].version);
    for (size_t i=(size_t)idx;i+1<dl.count;i++) dl.deps[i]=dl.deps[i+1];
    dl.count--;
    write_manifest(&dl);
    deps_free(&dl);
    printf("Removed module '%s' from %s\n", module_name, MANIFEST_FILE);

    char *dir = pkg_install_dir(module_name);
    char cmd[2048];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", dir);
    if (system(cmd) != 0) {
        fprintf(stderr, "Warning: could not remove installed package directory '%s'\n", dir);
    }
    free(dir);
}

void mod_install(void) {
    DepList dl;
    if (!read_manifest(&dl)) {
        printf("No manifest found. Create one with 'cln mod add <name>' or 'cln init'.\n");
        return;
    }
    if (dl.count == 0) {
        printf("No modules to install.\n");
        deps_free(&dl);
        return;
    }

    Resolver r;
    deps_init(&r.resolved);
    r.stack = NULL; r.stack_count = 0; r.stack_capacity = 0;

    for (size_t i=0;i<dl.count;i++) {
        resolve_dep(&r, dl.deps[i].name, dl.deps[i].version);
    }

    ensure_dir_recursive(PACKAGES_DIR);

    // Install each resolved package
    FILE *lock = fopen(LOCK_FILE, "w");
    if (!lock) fatal_error("Cannot write lock file '%s'", LOCK_FILE);
    fprintf(lock, "# Camelthon dependency lock file\n");
    for (size_t i=0;i<r.resolved.count;i++) {
        const char *name = r.resolved.deps[i].name;
        const char *version = r.resolved.deps[i].version;
        char *src = pkg_registry_dir(name, version);
        char *dst = pkg_install_dir(name);
        char cmd[4096];
        snprintf(cmd, sizeof(cmd), "rm -rf '%s'", dst);
        if (system(cmd) != 0) { /* ignore */ }
        copy_dir_recursive(src, dst);
        char hash[65];
        compute_dir_hash(dst, hash);
        fprintf(lock, "%s %s %s\n", name, version, hash);
        printf("Installed %s %s (%s)\n", name, version, hash);
        free(src); free(dst);
    }
    fclose(lock);
    printf("Wrote lock file %s\n", LOCK_FILE);

    deps_free(&r.resolved);
    free(r.stack);
    deps_free(&dl);
}

void mod_update(void) {
    printf("Updating modules from local registry...\n");
    // Local-only registry: update means re-resolve and reinstall latest declared versions.
    // Without a remote protocol, versions are fixed by the manifest, so this reinstalls.
    mod_install();
}

void mod_info(const char *module_name) {
    DepList dl;
    const char *version = NULL;
    char *found_version = NULL;
    if (read_manifest(&dl)) {
        int idx = deps_find(&dl, module_name);
        if (idx >= 0) { found_version = strdup_safe(dl.deps[idx].version); version = found_version; }
    }
    if (!version) version = DEFAULT_VERSION;

    char *dir = pkg_registry_dir(module_name, version);
    char meta[2048];
    snprintf(meta, sizeof(meta), "%s/mod.cmlcfg", dir);
    struct stat st;
    if (stat(dir, &st) != 0) {
        printf("Module '%s' not found in local registry at version %s.\n", module_name, version);
        printf("Registry path: %s\n", dir);
    } else {
        printf("Module: %s\n", module_name);
        printf("Version: %s\n", version);
        printf("Registry path: %s\n", dir);
        char *content = read_file_to_string(meta);
        if (content) {
            printf("Metadata:\n%s\n", content);
            free(content);
        } else {
            printf("(no mod.cmlcfg metadata)\n");
        }
        char hash[65];
        compute_dir_hash(dir, hash);
        printf("Integrity (sha256): %s\n", hash);
    }
    free(dir);
    if (found_version) free(found_version);
    deps_free(&dl);
}

// Source-file uses() dependency resolution: validates existence & circular imports
bool resolve_source_uses(const char *source_path, char **visited, size_t *visited_count) {
    for (size_t i=0;i<*visited_count;i++) {
        if (strcmp(visited[i], source_path)==0) {
            fprintf(stderr, "Circular dependency detected in uses(): %s\n", source_path);
            return false;
        }
    }
    struct stat st;
    if (stat(source_path, &st) != 0) {
        fprintf(stderr, "Missing file referenced by uses(): %s\n", source_path);
        return false;
    }
    return true;
}
