/* Luat choi Ma soi thuan (dac ta muc 6): khong socket, khong dong ho, khong file.
 * Nguoi choi la chi so 0..n-1; ngau nhien truyen vao bang seed. */
#ifndef WW_GAME_H
#define WW_GAME_H

#include <stdint.h>

#include "../common/config.h"
#include "../common/protocol.h"

/* Role: gia tri SpecialRole (ROLE_WOLFSEER..ROLE_IDIOT) hoac 2 vai luon co */
enum { ROLE_WOLF = ROLE__COUNT, ROLE_VILLAGER, ROLE__ALL };
typedef int Role;

typedef enum { GE_OK, GE_NOT_IN_GAME, GE_DEAD, GE_WRONG_PHASE, GE_WRONG_ROLE,
               GE_ALREADY, GE_NO_POTION, GE_NO_BITE, GE_BAD_TARGET } GameErr;
typedef enum { WIN_NONE, WIN_VILLAGE, WIN_WOLVES, WIN_IDIOT } Winner;
typedef enum { DC_BITTEN, DC_POISONED, DC_HANGED, DC_SHOT, DC_QUIT } DeathCause;
typedef enum { CH_NONE, CH_PUBLIC, CH_WOLF, CH_DEAD } ChatChan;
enum { FV_NONE = 0, FV_HANG, FV_SPARE };   /* phieu treo/tha */

typedef struct {
    char name[USERNAME_MAX + 1];
    Role role;
    int  alive, quit;
    int  elder_lives;          /* 2 voi Gia lang luc dau, 0 voi vai khac */
} GamePlayer;

typedef struct {
    int        n;
    GamePlayer p[MAX_PLAYERS];
    GamePhase  phase;
    int        day;            /* 0 o ROLE_REVEAL, dem 1 = 1 */
    int        bite;           /* nguoi Soi chon can dem nay, -1 neu khong */
    int        nominee;        /* -1 neu khong ai len gian */
    Winner     winner;
    /* ---- noi bo cua game.c, nguoi goi khong dung ---- */
    int        wolf_vote[MAX_PLAYERS]; /* phieu can, -1 neu chua chon */
    int        seer_done, wolfseer_done;
    int        guard_target;   /* dem nay, -1 neu chua chon */
    int        guard_prev;     /* dem ngay truoc, -1 neu khong bao ve ai */
    int        save_used, poison_used; /* ca van */
    int        saved;          /* da cuu dem nay */
    int        poisoned;       /* bi dau doc dem nay, -1 */
    int        witch_skipped;
    int        hunter;         /* Tho san cho ban, -1 */
    GamePhase  after_hunter;   /* pha tiep theo sau HUNTER */
    int        shot_done, shot_target; /* phat ban cho ap dung, -1 */
    int        nom_vote[MAX_PLAYERS];  /* -2 chua bau, -1 bo qua */
    int        final_vote[MAX_PLAYERS]; /* FV_* */
} Game;

typedef struct { int idx; DeathCause cause; } GameDeath;

typedef struct {
    GamePhase from, to;
    int       ndeaths;
    GameDeath deaths[MAX_PLAYERS];
    int       bite;               /* khi to == WITCH: nguoi bi can, -1 neu khong */
    int       elder_hit;          /* Gia lang mat 1 mang dem nay (chi de log) */
    int       votes[MAX_PLAYERS]; /* from == NOMINATE: muc tieu (-1 bo qua, -2 khong bau);
                                     from == FINAL_VOTE: FV_* */
    int       nominee;            /* from == NOMINATE: nguoi len gian, -1 */
    int       hang, spare;        /* from == FINAL_VOTE */
    int       hanged;             /* -1 */
    Winner    winner;
} GameReport;

/* ---- chia vai, khoi tao ---- */
/* -1 neu n ngoai MIN_PLAYERS..MAX_PLAYERS. */
int  game_deal(Role out[], int n, const int roles_on[ROLE__COUNT], uint64_t seed);
int  game_init(Game *g, int n, const char *const names[],
               const int roles_on[ROLE__COUNT], uint64_t seed);
void game_init_fixed(Game *g, int n, const char *const names[], const Role roles[]); /* cho test */

int  game_find(const Game *g, const char *name);       /* khong phan biet hoa thuong; -1 */
int  game_wolf_mates(const Game *g, int a, int out[]); /* cac Soi khac; 0 neu a khong phai Soi */
const char *game_role_name(Role r);                     /* "WITCH", "WOLF", "VILLAGER"; NULL */
int  game_is_wolf(Role r);                              /* WOLF hoac WOLFSEER */

/* ---- hanh dong ---- */
GameErr game_wolf_vote(Game *g, int a, int t);
GameErr game_wolfseer(Game *g, int a, int t, int *is_seer);
GameErr game_see(Game *g, int a, int t, int *is_wolf);
GameErr game_guard(Game *g, int a, int t);
GameErr game_witch_save(Game *g, int a);
GameErr game_witch_poison(Game *g, int a, int t);
GameErr game_witch_skip(Game *g, int a);
GameErr game_nominate(Game *g, int a, int t);   /* t = -1: bo qua */
GameErr game_final(Game *g, int a, int fv);     /* FV_HANG / FV_SPARE */
GameErr game_shoot(Game *g, int a, int t);      /* ap dung khi roi pha HUNTER */
void    game_quit(Game *g, int a, GameReport *rep);

/* ---- doc trang thai ---- */
void game_witch_potions(const Game *g, int *save_left, int *poison_left); /* 1 = con */
int  game_pending_hunter(const Game *g);   /* Tho san dang cho ban; -1 neu khong */

/* ---- trinh tu pha, chat, ket qua ---- */
int      game_phase_done(const Game *g);
void     game_advance(Game *g, GameReport *rep);
ChatChan game_chat_channel(const Game *g, int a);
Winner   game_check_win(const Game *g);
int      game_player_won(const Game *g, int a);  /* sau khi ENDED */
int      game_new_score(int old, int won);       /* +SCORE_WIN / -SCORE_LOSS, san 0 */

#endif
