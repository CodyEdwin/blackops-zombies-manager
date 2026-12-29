/*
 * zmtool - unofficial Black Ops Zombies modding toolkit (CLI, C only).
 *
 * The in-game mod loads game modes from
 *   ~/.config/blackops-zombies-manager/modes/<id>/mode.ini
 * zmtool scaffolds, validates, installs and lists those mode definitions and
 * reports FastFile (.ff) container headers. It is the command-line half of
 * the modding suite; the in-game BLACK OPS ZOMBIES lobby is the runtime.
 *
 * Commands:
 *   zmtool init <id>                create modes/<id>/mode.ini from template
 *   zmtool check <mode.ini|dir>     validate a mode definition
 *   zmtool list                     list installed user modes
 *   zmtool install <dir>            validate + copy a mode into the modes dir
 *   zmtool remove <id>              remove an installed user mode
 *   zmtool ff-info <file.ff>        print a FastFile header summary
 */
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <zlib.h>

#define ZM_VERSION "0.7.0"

#define MAX_KEYS 64
#define MAX_WEAPONS 64

typedef struct {
    char key[64];
    char value[512];
} IniEntry;

typedef struct {
    IniEntry entries[MAX_KEYS];
    int count;
} Ini;

static void print_usage(FILE *out)
{
    fprintf(out,
            "zmtool %s - unofficial Black Ops Zombies modding toolkit\n"
            "\n"
            "Usage:\n"
            "  zmtool init <id>                 scaffold modes/<id>/mode.ini\n"
            "  zmtool check <mode.ini|dir>      validate a mode definition\n"
            "  zmtool list                      list installed user modes\n"
            "  zmtool install <dir>             validate and install a mode\n"
            "  zmtool remove <id>               remove an installed user mode\n"
            "  zmtool ff-info <file.ff>         FastFile header + payload summary\n"
            "  zmtool ff-unpack <in.ff> [raw]   inflate a .ff to its raw zone payload\n"
            "  zmtool ff-pack <raw> <out.ff>    compress a raw payload back to .ff\n"
            "\n"
            "Options: --dir <modes dir> (default: $HOME/.config/blackops-zombies-manager/modes)\n",
            ZM_VERSION);
}

static const char *default_modes_dir(void)
{
    static char dir[1024];
    const char *home = getenv("HOME");
    if (home == NULL || *home == '\0') {
        home = ".";
    }
    snprintf(dir, sizeof(dir), "%s/.config/blackops-zombies-manager/modes", home);
    return dir;
}

static int mkdir_p(const char *path)
{
    char tmp[1024];
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (char *p = tmp + 1; *p; ++p) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) {
                return -1;
            }
            *p = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) {
        return -1;
    }
    return 0;
}

static char *trim(char *s)
{
    while (*s && isspace((unsigned char)*s)) {
        ++s;
    }
    char *end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1])) {
        *--end = '\0';
    }
    return s;
}

static int valid_id(const char *id)
{
    if (id == NULL || *id == '\0' || strlen(id) > 48) {
        return 0;
    }
    for (const char *p = id; *p; ++p) {
        if (!(isalnum((unsigned char)*p) || *p == '_' || *p == '-')) {
            return 0;
        }
    }
    return 1;
}

static int reserved_id(const char *id)
{
    return strcmp(id, "standard") == 0 || strcmp(id, "one_shot") == 0 ||
           strcmp(id, "gun_game") == 0;
}

/* Minimal key=value INI reader (sections and comments are ignored). */
static int ini_load(const char *path, Ini *ini)
{
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        return -1;
    }
    ini->count = 0;
    char line[1024];
    while (fgets(line, sizeof(line), f) != NULL) {
        char *s = trim(line);
        if (*s == '\0' || *s == '#' || *s == ';' || *s == '[') {
            continue;
        }
        char *eq = strchr(s, '=');
        if (eq == NULL || ini->count >= MAX_KEYS) {
            continue;
        }
        *eq = '\0';
        char *key = trim(s);
        char *val = trim(eq + 1);
        size_t vl = strlen(val);
        if (vl >= 2 && ((val[0] == '"' && val[vl - 1] == '"') ||
                        (val[0] == '\'' && val[vl - 1] == '\''))) {
            val[vl - 1] = '\0';
            val++;
        }
        IniEntry *e = &ini->entries[ini->count++];
        snprintf(e->key, sizeof(e->key), "%s", key);
        snprintf(e->value, sizeof(e->value), "%s", val);
    }
    fclose(f);
    return 0;
}

static const char *ini_get(const Ini *ini, const char *key)
{
    for (int i = 0; i < ini->count; ++i) {
        if (strcasecmp(ini->entries[i].key, key) == 0) {
            return ini->entries[i].value;
        }
    }
    return NULL;
}

static int valid_number(const char *s, double lo, double hi, double *out)
{
    if (s == NULL || *s == '\0') {
        return 0;
    }
    char *end = NULL;
    double v = strtod(s, &end);
    while (end && *end && isspace((unsigned char)*end)) {
        ++end;
    }
    if (end == s || (end && *end != '\0')) {
        return 0;
    }
    if (!(v >= lo && v <= hi)) {
        return 0;
    }
    if (out) {
        *out = v;
    }
    return 1;
}

/* Validate a mode.ini; prints a summary. Returns 0 when valid. */
static int check_mode_file(const char *path, const char *id_hint)
{
    Ini ini;
    if (ini_load(path, &ini) != 0) {
        fprintf(stderr, "error: cannot read %s: %s\n", path, strerror(errno));
        return 1;
    }
    int errors = 0;
    const char *name = ini_get(&ini, "name");
    if (name == NULL || *name == '\0') {
        fprintf(stderr, "error: missing 'name'\n");
        errors++;
    }
    if (id_hint != NULL && !valid_id(id_hint)) {
        fprintf(stderr, "error: invalid mode id '%s' (use a-z, 0-9, _ or -)\n", id_hint);
        errors++;
    }
    if (id_hint != NULL && reserved_id(id_hint)) {
        fprintf(stderr, "error: mode id '%s' is reserved for a built-in mode\n", id_hint);
        errors++;
    }
    static const struct {
        const char *key;
        double lo, hi;
    } ranges[] = {
        { "player_damage_mult", 0.01, 1000.0 }, { "zombie_health_mult", 0.01, 100.0 },
        { "hunger_interval_ms", 0, 600000 },    { "hunger_damage", 0, 500 },
        { "kill_heal", 0, 500 },
    };
    for (size_t i = 0; i < sizeof(ranges) / sizeof(ranges[0]); ++i) {
        const char *v = ini_get(&ini, ranges[i].key);
        if (v != NULL && !valid_number(v, ranges[i].lo, ranges[i].hi, NULL)) {
            fprintf(stderr, "error: %s='%s' out of range [%.2f .. %.2f]\n", ranges[i].key, v,
                    ranges[i].lo, ranges[i].hi);
            errors++;
        }
    }
    const char *reward = ini_get(&ini, "kill_reward");
    if (reward != NULL && strcasecmp(reward, "none") != 0 &&
        strcasecmp(reward, "next_weapon") != 0 && strcasecmp(reward, "random_weapon") != 0) {
        fprintf(stderr, "error: kill_reward='%s' (expected none|next_weapon|random_weapon)\n",
                reward);
        errors++;
    }
    if (reward != NULL && strcasecmp(reward, "none") != 0) {
        const char *list = ini_get(&ini, "kill_reward_list");
        if (list == NULL || *list == '\0') {
            fprintf(stderr, "error: kill_reward='%s' needs kill_reward_list\n", reward);
            errors++;
        } else {
            char copy[512];
            snprintf(copy, sizeof(copy), "%s", list);
            int weapons = 0;
            for (char *tok = strtok(copy, ","); tok != NULL; tok = strtok(NULL, ",")) {
                char *w = trim(tok);
                if (*w == '\0') {
                    continue;
                }
                int ok = 1;
                for (char *p = w; *p; ++p) {
                    if (!(isalnum((unsigned char)*p) || *p == '_')) {
                        ok = 0;
                    }
                }
                if (!ok) {
                    fprintf(stderr, "error: bad weapon id '%s' in kill_reward_list\n", w);
                    errors++;
                }
                weapons++;
            }
            if (weapons == 0) {
                fprintf(stderr, "error: kill_reward_list has no weapons\n");
                errors++;
            }
        }
    }
    /* Unknown keys are reported as warnings (forward compatible). */
    static const char *const known[] = {
        "name",        "description",   "player_damage_mult", "zombie_health_mult",
        "hunger_interval_ms", "hunger_damage", "kill_heal",   "kill_reward",
        "kill_reward_list",
    };
    for (int i = 0; i < ini.count; ++i) {
        int found = 0;
        for (size_t k = 0; k < sizeof(known) / sizeof(known[0]); ++k) {
            if (strcasecmp(ini.entries[i].key, known[k]) == 0) {
                found = 1;
            }
        }
        if (!found) {
            fprintf(stderr, "warning: unknown key '%s' (ignored by the mod)\n",
                    ini.entries[i].key);
        }
    }
    if (errors == 0) {
        printf("OK  %s\n", path);
        printf("    name               : %s\n", name ? name : id_hint ? id_hint : "?");
        const char *desc = ini_get(&ini, "description");
        if (desc) {
            printf("    description        : %s\n", desc);
        }
        printf("    player_damage_mult : %s\n",
               ini_get(&ini, "player_damage_mult") ? ini_get(&ini, "player_damage_mult") : "1.0");
        printf("    zombie_health_mult : %s\n",
               ini_get(&ini, "zombie_health_mult") ? ini_get(&ini, "zombie_health_mult") : "1.0");
        printf("    hunger             : %s every %s ms\n",
               ini_get(&ini, "hunger_damage") ? ini_get(&ini, "hunger_damage") : "0",
               ini_get(&ini, "hunger_interval_ms") ? ini_get(&ini, "hunger_interval_ms") : "0");
        printf("    kill_reward        : %s%s%s%s\n", reward ? reward : "none",
               ini_get(&ini, "kill_reward_list") ? " (" : "",
               ini_get(&ini, "kill_reward_list") ? ini_get(&ini, "kill_reward_list") : "",
               ini_get(&ini, "kill_reward_list") ? ")" : "");
    }
    return errors ? 1 : 0;
}

static int cmd_init(const char *id, const char *modes_dir)
{
    if (!valid_id(id)) {
        fprintf(stderr, "error: invalid mode id '%s' (use a-z, 0-9, _ or -)\n", id);
        return 1;
    }
    if (reserved_id(id)) {
        fprintf(stderr, "error: '%s' is a built-in mode id; pick another id\n", id);
        return 1;
    }
    char dir[1200];
    char file[1300];
    snprintf(dir, sizeof(dir), "%s/%s", modes_dir, id);
    snprintf(file, sizeof(file), "%s/mode.ini", dir);
    if (mkdir_p(dir) != 0) {
        fprintf(stderr, "error: cannot create %s: %s\n", dir, strerror(errno));
        return 1;
    }
    FILE *f = fopen(file, "r");
    if (f != NULL) {
        fclose(f);
        fprintf(stderr, "error: %s already exists\n", file);
        return 1;
    }
    f = fopen(file, "w");
    if (f == NULL) {
        fprintf(stderr, "error: cannot write %s: %s\n", file, strerror(errno));
        return 1;
    }
    fprintf(f,
            "# Black Ops Zombies game mode (%s)\n"
            "# Loaded by the in-game BLACK OPS ZOMBIES lobby. Validate with:\n"
            "#   zmtool check \"%s\"\n"
            "\n"
            "[mode]\n"
            "name = %s\n"
            "description = A custom Black Ops Zombies game mode.\n"
            "\n"
            "# Zombies are tougher or player bullets hit harder (1.0 = normal).\n"
            "player_damage_mult = 1.0\n"
            "zombie_health_mult = 1.0\n"
            "\n"
            "# Survival hunger: every interval the player loses HP (0 ms = off).\n"
            "hunger_interval_ms = 0\n"
            "hunger_damage = 8\n"
            "\n"
            "# Zombie kill reward.\n"
            "kill_heal = 0\n"
            "kill_reward = none\n"
            "# kill_reward = next_weapon | random_weapon\n"
            "# kill_reward_list = mp5k_zm, ak74u_zm, galil_zm, ray_gun_zm\n",
            id, file, id);
    fclose(f);
    printf("Created %s\n", file);
    return 0;
}

static int cmd_list(const char *modes_dir)
{
    printf("Built-in modes (in the mod):\n");
    printf("  standard   Standard Survival\n");
    printf("  one_shot   One Shot\n");
    printf("  gun_game   Gun Game\n");
    printf("\nUser modes in %s:\n", modes_dir);
    /* Portable directory scan via opendir. */
    {
        DIR *d = opendir(modes_dir);
        if (d == NULL) {
            printf("  (none - directory does not exist yet)\n");
            return 0;
        }
        struct dirent *ent;
        int shown = 0;
        while ((ent = readdir(d)) != NULL) {
            if (ent->d_name[0] == '.') {
                continue;
            }
            char ini_path[1300];
            snprintf(ini_path, sizeof(ini_path), "%s/%s/mode.ini", modes_dir, ent->d_name);
            Ini ini;
            if (ini_load(ini_path, &ini) == 0) {
                const char *name = ini_get(&ini, "name");
                const char *desc = ini_get(&ini, "description");
                printf("  %-16s %s\n", ent->d_name, name ? name : ent->d_name);
                if (desc) {
                    printf("  %-16s   %s\n", "", desc);
                }
                shown++;
            }
        }
        closedir(d);
        if (shown == 0) {
            printf("  (no user modes installed)\n");
        }
    }
    return 0;
}

static int copy_file(const char *src, const char *dst)
{
    FILE *in = fopen(src, "rb");
    if (in == NULL) {
        return -1;
    }
    FILE *out = fopen(dst, "wb");
    if (out == NULL) {
        fclose(in);
        return -1;
    }
    char buf[8192];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            fclose(in);
            fclose(out);
            return -1;
        }
    }
    fclose(in);
    fclose(out);
    return 0;
}

static int cmd_install(const char *src_dir, const char *modes_dir)
{
    char id[128];
    const char *base = strrchr(src_dir, '/');
    base = base != NULL ? base + 1 : src_dir;
    snprintf(id, sizeof(id), "%s", base);
    size_t il = strlen(id);
    while (il > 0 && id[il - 1] == '/') {
        id[--il] = '\0';
    }
    char src_ini[1300];
    struct stat st;
    snprintf(src_ini, sizeof(src_ini), "%s/mode.ini", src_dir);
    if (stat(src_ini, &st) == 0) {
        if (check_mode_file(src_ini, id) != 0) {
            fprintf(stderr, "error: mode validation failed; not installed\n");
            return 1;
        }
    } else if (stat(src_dir, &st) == 0 && S_ISREG(st.st_mode)) {
        snprintf(src_ini, sizeof(src_ini), "%s", src_dir);
        const char *slash = strrchr(src_dir, '/');
        const char *file = slash != NULL ? slash + 1 : src_dir;
        size_t fl = strlen(file);
        if (fl > 8 && strcmp(file + fl - 8, ".mode.ini") == 0) {
            snprintf(id, sizeof(id), "%.*s", (int)(fl - 8), file);
            if (check_mode_file(src_ini, id) != 0) {
                fprintf(stderr, "error: mode validation failed; not installed\n");
                return 1;
            }
        } else {
            fprintf(stderr, "error: %s is not a directory with mode.ini\n", src_dir);
            return 1;
        }
    } else {
        fprintf(stderr, "error: %s is not a directory with mode.ini\n", src_dir);
        return 1;
    }
    if (!valid_id(id) || reserved_id(id)) {
        fprintf(stderr, "error: invalid or reserved mode id '%s'\n", id);
        return 1;
    }
    char dst_dir[1300];
    char dst_ini[1400];
    snprintf(dst_dir, sizeof(dst_dir), "%s/%s", modes_dir, id);
    snprintf(dst_ini, sizeof(dst_ini), "%s/mode.ini", dst_dir);
    if (mkdir_p(dst_dir) != 0 || copy_file(src_ini, dst_ini) != 0) {
        fprintf(stderr, "error: cannot install to %s: %s\n", dst_ini, strerror(errno));
        return 1;
    }
    printf("Installed mode '%s' -> %s\n", id, dst_ini);
    printf("It appears in the in-game BLACK OPS ZOMBIES lobby mode selector (LEFT/RIGHT).\n");
    return 0;
}

static int cmd_remove(const char *id, const char *modes_dir)
{
    if (!valid_id(id) || reserved_id(id)) {
        fprintf(stderr, "error: invalid or built-in mode id '%s'\n", id);
        return 1;
    }
    char dir[1300];
    char ini[1400];
    snprintf(dir, sizeof(dir), "%s/%s", modes_dir, id);
    snprintf(ini, sizeof(ini), "%s/mode.ini", dir);
    if (unlink(ini) != 0) {
        fprintf(stderr, "error: cannot remove %s: %s\n", ini, strerror(errno));
        return 1;
    }
    rmdir(dir);
    printf("Removed mode '%s'\n", id);
    return 0;
}

static uint32_t rd32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* ---- FastFile container helpers ----------------------------------------
 * T5 (Black Ops) .ff layout: 8-byte magic "IWffu100", u32 header constant
 * (0x1d9 = 473), one zlib stream with the zone payload, then 24 zero bytes.
 * ff-unpack / ff-pack expose that payload as a flat file. */

static unsigned char *read_whole_file(const char *path, size_t *size_out)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > (long)(512L * 1024 * 1024)) {
        fclose(f);
        return NULL;
    }
    unsigned char *buf = malloc((size_t)sz);
    if (buf == NULL) {
        fclose(f);
        return NULL;
    }
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *size_out = (size_t)sz;
    return buf;
}

static int write_whole_file(const char *path, const unsigned char *data, size_t size)
{
    FILE *f = fopen(path, "wb");
    if (f == NULL) {
        return -1;
    }
    int ok = fwrite(data, 1, size, f) == size;
    fclose(f);
    return ok ? 0 : -1;
}

/* Inflate the zlib payload that starts at `offset`. Returns malloc'ed data. */
static unsigned char *ff_inflate(const unsigned char *file, size_t file_size, size_t offset,
                                 size_t *out_size)
{
    z_stream zs;
    memset(&zs, 0, sizeof(zs));
    if (inflateInit(&zs) != Z_OK) {
        return NULL;
    }
    zs.next_in = (Bytef *)(file + offset);
    zs.avail_in = (uInt)(file_size - offset);
    size_t cap = 4 * 1024 * 1024;
    size_t len = 0;
    unsigned char *out = malloc(cap);
    if (out == NULL) {
        inflateEnd(&zs);
        return NULL;
    }
    for (;;) {
        if (len == cap) {
            size_t ncap = cap * 2;
            unsigned char *n = realloc(out, ncap);
            if (n == NULL) {
                free(out);
                inflateEnd(&zs);
                return NULL;
            }
            out = n;
            cap = ncap;
        }
        zs.next_out = out + len;
        zs.avail_out = (uInt)(cap - len);
        int rc = inflate(&zs, Z_NO_FLUSH);
        len = cap - zs.avail_out;
        if (rc == Z_STREAM_END) {
            break;
        }
        if (rc != Z_OK && rc != Z_BUF_ERROR) {
            free(out);
            inflateEnd(&zs);
            return NULL;
        }
        if (rc == Z_BUF_ERROR && zs.avail_in == 0) {
            free(out);
            inflateEnd(&zs);
            return NULL;
        }
    }
    inflateEnd(&zs);
    *out_size = len;
    return out;
}

static int cmd_ff_info(const char *path)
{
    size_t size = 0;
    unsigned char *d = read_whole_file(path, &size);
    if (d == NULL) {
        fprintf(stderr, "error: cannot read %s\n", path);
        return 1;
    }
    if (size < 16) {
        fprintf(stderr, "error: file too small to be a FastFile\n");
        free(d);
        return 1;
    }
    printf("FastFile: %s\n", path);
    printf("  file size     : %zu bytes\n", size);
    printf("  magic         : %.8s\n", d);
    if (memcmp(d, "IWff", 4) != 0) {
        printf("  (no IWff magic: not a Call of Duty FastFile zone)\n");
        free(d);
        return 0;
    }
    printf("  header field  : 0x%08x (%u)\n", rd32(d + 8), rd32(d + 8));
    size_t payload = 0;
    unsigned char *raw = ff_inflate(d, size, 12, &payload);
    if (raw != NULL) {
        printf("  payload       : zlib stream @0x0c, %zu bytes uncompressed\n", payload);
        free(raw);
    } else {
        printf("  payload       : not a zlib stream (raw/unrecognised)\n");
    }
    printf("  structure     : 8-byte magic + u32 + zlib(payload) + trailing zeros\n");
    free(d);
    return 0;
}

static int cmd_ff_unpack(const char *path, const char *out_path)
{
    size_t size = 0;
    unsigned char *d = read_whole_file(path, &size);
    if (d == NULL) {
        fprintf(stderr, "error: cannot read %s\n", path);
        return 1;
    }
    if (size < 16 || memcmp(d, "IWff", 4) != 0) {
        fprintf(stderr, "error: %s is not an IWff FastFile\n", path);
        free(d);
        return 1;
    }
    size_t payload = 0;
    unsigned char *raw = ff_inflate(d, size, 12, &payload);
    if (raw == NULL) {
        fprintf(stderr, "error: payload is not a zlib stream\n");
        free(d);
        return 1;
    }
    char auto_out[1400];
    if (out_path == NULL) {
        snprintf(auto_out, sizeof(auto_out), "%s.payload", path);
        out_path = auto_out;
    }
    if (write_whole_file(out_path, raw, payload) != 0) {
        fprintf(stderr, "error: cannot write %s: %s\n", out_path, strerror(errno));
        free(raw);
        free(d);
        return 1;
    }
    printf("Unpacked %s\n  payload : %s (%zu bytes)\n  header  : magic=%.8s field=0x%08x\n",
           path, out_path, payload, d, rd32(d + 8));
    free(raw);
    free(d);
    return 0;
}

static int cmd_ff_pack(const char *payload_path, const char *out_path)
{
    size_t size = 0;
    unsigned char *raw = read_whole_file(payload_path, &size);
    if (raw == NULL) {
        fprintf(stderr, "error: cannot read %s\n", payload_path);
        return 1;
    }
    if (out_path == NULL) {
        fprintf(stderr, "error: ff-pack needs an output .ff path\n");
        free(raw);
        return 1;
    }
    uLongf comp_cap = compressBound((uLong)size);
    unsigned char *comp = malloc(comp_cap);
    if (comp == NULL) {
        free(raw);
        return 1;
    }
    if (compress2(comp, &comp_cap, raw, (uLong)size, 9) != Z_OK) {
        fprintf(stderr, "error: zlib compression failed\n");
        free(comp);
        free(raw);
        return 1;
    }
    size_t total = 12 + comp_cap + 24;
    unsigned char *ff = malloc(total);
    if (ff == NULL) {
        free(comp);
        free(raw);
        return 1;
    }
    memset(ff, 0, total);
    memcpy(ff, "IWffu100", 8);
    const uint32_t hdr = 0x1d9;
    ff[8] = (unsigned char)(hdr & 0xff);
    ff[9] = (unsigned char)((hdr >> 8) & 0xff);
    ff[10] = (unsigned char)((hdr >> 16) & 0xff);
    ff[11] = (unsigned char)((hdr >> 24) & 0xff);
    memcpy(ff + 12, comp, comp_cap);
    /* 24 zero bytes of padding are part of the T5 container. */
    if (write_whole_file(out_path, ff, total) != 0) {
        fprintf(stderr, "error: cannot write %s: %s\n", out_path, strerror(errno));
        free(ff);
        free(comp);
        free(raw);
        return 1;
    }
    printf("Packed %s\n  into    : %s (%zu bytes, payload %zu bytes)\n", payload_path, out_path,
           total, size);
    free(ff);
    free(comp);
    free(raw);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 2 || strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0) {
        print_usage(argc < 2 ? stderr : stdout);
        return argc < 2 ? 2 : 0;
    }
    if (strcmp(argv[1], "--version") == 0) {
        printf("zmtool %s\n", ZM_VERSION);
        return 0;
    }
    const char *modes_dir = default_modes_dir();
    const char *args[8] = {0};
    int nargs = 0;
    for (int i = 2; i < argc && nargs < 8; ++i) {
        if (strcmp(argv[i], "--dir") == 0 && i + 1 < argc) {
            modes_dir = argv[++i];
        } else {
            args[nargs++] = argv[i];
        }
    }
    const char *cmd = argv[1];
    if (strcmp(cmd, "init") == 0) {
        if (nargs < 1) {
            print_usage(stderr);
            return 2;
        }
        return cmd_init(args[0], modes_dir);
    }
    if (strcmp(cmd, "check") == 0) {
        if (nargs < 1) {
            print_usage(stderr);
            return 2;
        }
        const char *path = args[0];
        char ini_path[1300];
        const char *id = NULL;
        struct stat st;
        if (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) {
            snprintf(ini_path, sizeof(ini_path), "%s/mode.ini", path);
            const char *base = strrchr(path, '/');
            base = base != NULL ? base + 1 : path;
            static char idbuf[128];
            snprintf(idbuf, sizeof(idbuf), "%s", base);
            size_t l = strlen(idbuf);
            while (l > 0 && idbuf[l - 1] == '/') {
                idbuf[--l] = '\0';
            }
            id = idbuf;
            path = ini_path;
        }
        return check_mode_file(path, id);
    }
    if (strcmp(cmd, "list") == 0) {
        return cmd_list(modes_dir);
    }
    if (strcmp(cmd, "install") == 0) {
        if (nargs < 1) {
            print_usage(stderr);
            return 2;
        }
        return cmd_install(args[0], modes_dir);
    }
    if (strcmp(cmd, "remove") == 0) {
        if (nargs < 1) {
            print_usage(stderr);
            return 2;
        }
        return cmd_remove(args[0], modes_dir);
    }
    if (strcmp(cmd, "ff-info") == 0) {
        if (nargs < 1) {
            print_usage(stderr);
            return 2;
        }
        return cmd_ff_info(args[0]);
    }
    if (strcmp(cmd, "ff-unpack") == 0) {
        if (nargs < 1) {
            print_usage(stderr);
            return 2;
        }
        return cmd_ff_unpack(args[0], nargs >= 2 ? args[1] : NULL);
    }
    if (strcmp(cmd, "ff-pack") == 0) {
        if (nargs < 2) {
            print_usage(stderr);
            return 2;
        }
        return cmd_ff_pack(args[0], args[1]);
    }
    fprintf(stderr, "error: unknown command '%s'\n\n", cmd);
    print_usage(stderr);
    return 2;
}
