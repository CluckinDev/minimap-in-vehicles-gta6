/* Minimap visible seulement en véhicule (GTA VI 1.0.2.1, PengVIn ABI 1).
 *
 * Le jeu choisit le mode de sa minimap dans une fonction (RVA 0xB842D0) : 0 = réglage normal,
 * 2 = Off (relevé en jeu le 22/12). À pied, on remplace la valeur renvoyée par 2 ; en véhicule on ne
 * touche à rien. Aucune écriture dans les réglages du joueur. Signature différente = mod refusé.
 *
 * L'affichage lui-même dépend d'une seconde lecture du réglage, dans l'interface (RVA 0x323760) : voir plus bas.
 *
 * Compiler : cc -shared -fPIC -O2 -Wall -Wextra minimap_voiture.c -o ../libminimap_voiture.so
 */
#include "pengvin_mod.h"
#include <stdio.h>
#include <string.h>

#define RVA_MODE 0xB842D0u
#define MODE_OFF 2u
#define PROLOGUE 5u /* push rsi ; sub rsp,20h : deux instructions entières */
#define H_PLAYER_PED_ID 0x6471F11FF69D8A77ull
#define H_IS_PED_IN_ANY_VEHICLE 0xE2DA35F466854298ull

static const uint8_t SIGNATURE[] = {
    0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x05, 0x04, 0xFA, 0xF4, 0x09, 0x48, 0x89, 0xCE, 0x48,
    0x8B, 0x48, 0x08, 0x48, 0x8B, 0x01, 0xFF, 0x50, 0x48, 0x8A, 0x96, 0xC8, 0x04, 0x00, 0x00};

static const pengvin_host_api_t *hote;
static pengvin_config_id_t option;
static uint64_t cacher; /* 1 = à pied ; lu par le crochet sur d'autres fils d'exécution */
static uint32_t journal;

#define LOG(niveau, texte) hote->log(hote->ctx, (niveau), PENGVIN_UTF8_LIT(texte))

static void apres_mode(uintptr_t user, pengvin_regs_t *regs) {
    (void)user;
    if (__atomic_load_n(&cacher, __ATOMIC_ACQUIRE) != 0) {
        regs->rax = MODE_OFF;
    }
}

/* L'interface du jeu a sa propre condition « réglage minimap = X » (objet : table, puis X à +8), qui lit le réglage
 * sans passer par la fonction ci-dessus. À pied, on lui présente un objet de remplacement pour qu'elle réponde
 * comme si le réglage était Off. L'objet du jeu et le réglage du joueur ne sont jamais modifiés. */
#define RVA_CONDITION 0x323760u
#define RVA_REGLAGES 0xAAD3CE0u
#define REGLAGE_MINIMAP 0x330u
static const uint8_t SIGNATURE_CONDITION[] = {
    0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE, 0x48, 0x8B, 0x0D, 0x71, 0x05, 0x7B, 0x0A, 0x48, 0x8B, 0x01, 0xFF,
    0x50, 0x48, 0x8B, 0x80, 0x30, 0x03, 0x00, 0x00, 0x3B, 0x46, 0x08, 0x0F, 0x94, 0xC0, 0x48, 0x83, 0xC4, 0x20, 0x5E,
    0xC3};
typedef struct { uint64_t table; int32_t mode, vide; } condition_t;
static condition_t reponse_oui = {0, -2, 0}, reponse_non = {0, -1, 0};
static uint32_t modes_vus, modes_notes; /* bit X = condition « = X » évaluée à pied */

static void avant_condition(uintptr_t user, pengvin_regs_t *regs) {
    (void)user;
    if (__atomic_load_n(&cacher, __ATOMIC_ACQUIRE) == 0 || regs->rcx < 0x10000 ||
        __atomic_load_n(&reponse_oui.mode, __ATOMIC_ACQUIRE) < 0) {
        return;
    }
    const int32_t mode = ((const condition_t *)regs->rcx)->mode; /* le jeu lit ce même champ juste après */
    __atomic_fetch_or(&modes_vus, 1u << (mode >= 0 && mode < 31 ? mode : 31), __ATOMIC_RELAXED);
    regs->rcx = (uint64_t)(mode == (int32_t)MODE_OFF ? &reponse_oui : &reponse_non);
}

/* Vrai seulement si le jeu confirme un personnage à pied ; au moindre doute, minimap normale. */
static bool a_pied(void) {
    uint64_t ped[2] = {0, 0}, dedans = 1;
    if (!hote->natives.invoke(H_PLAYER_PED_ID, NULL, 0, ped, 2) || (ped[0] == 0 && ped[1] == 0)) {
        return false;
    }
    const uint64_t args[5] = {ped[0], ped[1], 0, 0, 0};
    return hote->natives.invoke(H_IS_PED_IN_ANY_VEHICLE, args, 5, &dedans, 1) && (dedans & 0xFF) == 0;
}

/* Protection contre le plantage au chargement (22/12, 0x140D3B915) ------------------------------------------
 * PengVIn exécute les mods dans un script du jeu qu'il choisit par vote. S'il en prend un sans gestionnaire de
 * ressources, toute création (icône, invite, caméra…) lit une adresse nulle et le jeu se fige. La fonction qui
 * rend ce gestionnaire est accrochée : si elle rend « rien » pendant l'exécution des mods, et seulement là, on
 * rend celui d'un autre script du jeu. Aucune écriture dans la mémoire du jeu. */
#define RVA_GESTIONNAIRE 0xA54D90u
#define RVA_SCRIPTS 0x98C1840u /* nombre de cases (u32), puis à +8 l'adresse de la table {u32 id, ptr} */
#define FIL_ID 0x348u
#define FIL_ETAT 0x344u
#define FIL_GESTIONNAIRE 0x378u
#define ETAT_FINI 7u
static const uint8_t SIGNATURE_GESTIONNAIRE[] = {0x56, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8D,
                                                 0x74, 0x24, 0x2C, 0x48, 0x89, 0xF1, 0xE8};
static uint32_t preteur; /* script dont on prête le gestionnaire */
static uint32_t fil_note = UINT32_MAX;

/* La lecture de PengVIn ne rattrape pas une adresse impossible (au-delà de 47 bits) : la faute remonte jusqu'à VISE,
 * qui garde son verrou, et le jeu se fige (plantage du 22/12 à 12 h 29). On l'écarte donc avant. */
static bool lire(uintptr_t adresse, void *out, size_t n) {
    return adresse >= 0x10000 && adresse < 0x7FFFFFFFF000ull && n < 0x1000000 && hote->memory.read(adresse, out, n);
}

static void noter(pengvin_log_level_t niveau, const char *texte) {
    hote->log(hote->ctx, niveau, (pengvin_utf8_t){(const uint8_t *)texte, strlen(texte)});
}

static uint64_t gestionnaire_de(uint64_t fil) {
    uint8_t etat = ETAT_FINI;
    uint64_t g = 0, table = 0;
    if (!lire(fil + FIL_ETAT, &etat, 1) || etat == ETAT_FINI || !lire(fil + FIL_GESTIONNAIRE, &g, 8) ||
        !lire(g, &table, 8) || table < hote->title_base || table >= hote->title_base + hote->title_image_size) {
        return 0;
    }
    return g;
}

/* Le gestionnaire d'un autre script : toujours le même tant qu'il existe, sinon le plus ancien (sauf le n° 1,
 * qui se termine au chargement). */
static uint64_t emprunter(void) {
    struct { uint32_t id, vide; uint64_t fil; } cases[64];
    uint32_t nombre = 0, meilleur = 0;
    uint64_t table = 0, trouve = 0;
    if (!lire(hote->title_base + RVA_SCRIPTS, &nombre, 4) || nombre == 0 || nombre > 4096 ||
        !lire(hote->title_base + RVA_SCRIPTS + 8, &table, 8)) {
        return 0;
    }
    for (uint32_t i = 0; i < nombre; i += 64) {
        const uint32_t n = nombre - i < 64 ? nombre - i : 64;
        if (!lire(table + (uint64_t)i * 16, cases, (size_t)n * 16)) return 0;
        for (uint32_t k = 0; k < n; k++) {
            const uint32_t id = cases[k].id;
            if (id < 2 || (id != preteur && meilleur != 0 && id > meilleur)) continue;
            const uint64_t g = gestionnaire_de(cases[k].fil);
            if (g == 0) continue;
            if (id == preteur) return g;
            meilleur = id;
            trouve = g;
        }
    }
    if (trouve != 0) preteur = meilleur;
    return trouve;
}

static void apres_gestionnaire(uintptr_t user, pengvin_regs_t *regs) {
    (void)user;
    if (regs->rax != 0 || !hote->natives.on_script_thread()) return;
    const uint32_t avant = preteur;
    regs->rax = emprunter();
    if (preteur != avant || regs->rax == 0) {
        static uint32_t notes;
        char t[128];
        if (notes++ < 20) {
            snprintf(t, sizeof t, regs->rax ? "plantage évité : gestionnaire prêté par le script %u"
                                            : "aucun gestionnaire à prêter (dernier : %u)", preteur);
            noter(PENGVIN_LOG_WARN, t);
        }
    }
}

/* Journal : dans quel script du jeu PengVIn exécute les mods, et s'il a un gestionnaire. */
static void noter_script(void) {
    uint64_t fil = 0;
    uint32_t id = 0;
    if (!lire(hote->natives.script_thread() + 8, &fil, 8) || !lire(fil + FIL_ID, &id, 4) || id == fil_note) return;
    fil_note = id;
    char t[128];
    snprintf(t, sizeof t, "mods exécutés dans le script %u, gestionnaire %s", id,
             gestionnaire_de(fil) ? "présent" : "ABSENT");
    noter(PENGVIN_LOG_INFO, t);
}

/* Réglage actuel du joueur (lecture seule), pour que « oui » reste vrai quel que soit ce réglage ; -2 = illisible. */
static int32_t lire_reglage(void) {
    uint64_t p = 0, objet = 0, table = 0, f = 0;
    uint8_t code[8];
    int32_t decalage, mode;
    if (!lire(hote->title_base + RVA_REGLAGES, &p, 8) || !lire(p + 8, &objet, 8) || !lire(objet, &table, 8) ||
        !lire(table + 0x48, &f, 8) || !lire(f, code, 8) || code[0] != 0x48 || code[1] != 0x8D || code[2] != 0x81 ||
        code[7] != 0xC3) { /* lea rax,[rcx+n] ; ret */
        return -2;
    }
    memcpy(&decalage, code + 3, 4);
    if (!lire(objet + (int64_t)decalage + REGLAGE_MINIMAP, &mode, 4) || mode < 0 || mode > 16) return -2;
    return mode;
}

static void noter_modes(void) {
    const uint32_t vus = __atomic_load_n(&modes_vus, __ATOMIC_RELAXED);
    if (vus == modes_notes) return;
    modes_notes = vus;
    char t[96];
    snprintf(t, sizeof t, "condition de l'interface utilisée par le jeu (modes 0x%x)", vus);
    noter(PENGVIN_LOG_INFO, t);
}

static void on_tick(uintptr_t user, uint32_t frame, double dt, bool pret) {
    (void)user;
    (void)frame;
    (void)dt;
    noter_script();
    __atomic_store_n(&reponse_oui.mode, lire_reglage(), __ATOMIC_RELEASE);
    noter_modes();
    const uint64_t voulu = pret && hote->config.get_bool(hote->config.ctx, option) && a_pied();
    if (voulu != __atomic_load_n(&cacher, __ATOMIC_RELAXED)) {
        __atomic_store_n(&cacher, voulu, __ATOMIC_RELEASE);
        if (journal < 40) {
            journal++;
            if (voulu) {
                LOG(PENGVIN_LOG_INFO, "à pied : minimap masquée");
            } else {
                LOG(PENGVIN_LOG_INFO, "véhicule, chargement ou option coupée : minimap normale");
            }
        }
    }
}

static void on_shutdown(uintptr_t user) {
    (void)user;
    __atomic_store_n(&cacher, 0, __ATOMIC_RELEASE);
}

__attribute__((visibility("default")))
bool pengvin_mod_entry(const pengvin_host_api_t *h, pengvin_mod_callbacks_t *cb) {
    if (!h || !cb || h->abi_version != PENGVIN_MOD_ABI_VERSION ||
        h->size < offsetof(pengvin_host_api_t, input) || cb->size < sizeof(*cb)) {
        return false;
    }
    hote = h;
    const uintptr_t adresse = h->title_base + RVA_MODE;
    uint8_t lu[64];
    if (!h->memory.read(adresse, lu, sizeof SIGNATURE) || memcmp(lu, SIGNATURE, sizeof SIGNATURE) != 0) {
        LOG(PENGVIN_LOG_ERROR, "version du jeu non reconnue : mod inactif");
        return false;
    }
    if (!h->natives.exists(H_PLAYER_PED_ID) || !h->natives.exists(H_IS_PED_IN_ANY_VEHICLE)) {
        LOG(PENGVIN_LOG_ERROR, "fonctions natives introuvables : mod inactif");
        return false;
    }
    if (!h->memory.read(h->title_base + RVA_GESTIONNAIRE, lu, sizeof SIGNATURE_GESTIONNAIRE) ||
        memcmp(lu, SIGNATURE_GESTIONNAIRE, sizeof SIGNATURE_GESTIONNAIRE) != 0 ||
        !h->hooks.stage_entry(h->hooks.ctx, h->title_base + RVA_GESTIONNAIRE, SIGNATURE_GESTIONNAIRE, PROLOGUE,
                              NULL, apres_gestionnaire, 0, NULL)) {
        LOG(PENGVIN_LOG_ERROR, "protection contre le plantage impossible : mod inactif");
        return false;
    }
    option = h->config.register_bool(
        h->config.ctx, PENGVIN_UTF8_LIT("hide_on_foot"), PENGVIN_UTF8_LIT("Hide Minimap on Foot"),
        PENGVIN_UTF8_LIT("Shows the minimap only while you are in a vehicle."), true, NULL, 0);
    if (!h->hooks.stage_entry(h->hooks.ctx, adresse, SIGNATURE, PROLOGUE, NULL, apres_mode, 0, &cacher)) {
        LOG(PENGVIN_LOG_ERROR, "crochet refusé par PengVIn : mod inactif");
        return false;
    }
    if (!h->memory.read(h->title_base + RVA_CONDITION, lu, sizeof SIGNATURE_CONDITION) ||
        memcmp(lu, SIGNATURE_CONDITION, sizeof SIGNATURE_CONDITION) != 0 ||
        !h->hooks.stage_entry(h->hooks.ctx, h->title_base + RVA_CONDITION, SIGNATURE_CONDITION, PROLOGUE,
                              avant_condition, NULL, 0, &cacher)) {
        LOG(PENGVIN_LOG_ERROR, "condition de l'interface non reconnue : mod inactif");
        return false;
    }
    cb->tick = on_tick;
    cb->shutdown = on_shutdown;
    LOG(PENGVIN_LOG_INFO, "prêt : minimap seulement en véhicule");
    return true;
}
