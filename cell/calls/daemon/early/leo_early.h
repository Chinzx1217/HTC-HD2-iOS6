/* What the early run of this program hands to the daemon of the same start. See early.c */
#ifndef LEO_EARLY_H
#define LEO_EARLY_H
struct leo_hand {
	leo_u32 magic, check;                           /* check = crc32 of everything behind it */
	leo_u32 kept, lock_sum;                         /* pictures.c */
	leo_u32 good, half, sequence, saved_check, same, unmarked;      /* save.c */
	int wallpaper[4];
};
extern int leo_early_on;                                /* 1 = this is the early run */
extern int leo_early_take(struct leo_hand *);           /* 1 = the early run of this start has done it all */
extern void leo_early_give(struct leo_hand *);
extern int leo_save_give(struct leo_hand *);            /* save.c. 0 = not everything is back */
extern void leo_save_take(const struct leo_hand *);
extern int leo_save_board(void);                        /* 1 = SpringBoard has started already */
extern int leo_save_release(void);
extern void leo_time(const char *what, const char *more, leo_u32 number);
#endif
