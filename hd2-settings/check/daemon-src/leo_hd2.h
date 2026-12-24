/* sysctl kern.leohd2: the switches of the settings page "HTC HD2".
 * Read: anybody, struct leo_hd2_state. Write: root only, struct leo_hd2_set, one switch 0 or 1, or the note.
 * The same file is used by the kernel, by leo-wifi-dhcp and by the page. Own code. */
#ifndef LEO_HD2_H
#define LEO_HD2_H
enum { LEO_HD2_VERSION = 1, LEO_HD2_NAME = 96 };
enum { LEO_HD2_GPU = 1, LEO_HD2_SPEED, LEO_HD2_VIB, LEO_HD2_BACK, LEO_HD2_LED, LEO_HD2_NOTE };
enum { LEO_HD2_PICTURE = 7 };
enum { LEO_HD2_ALL = 0x3e };                    /* one bit for each switch: 1 << key */
/* what became of the GPU at this start of the phone; written once by leo-wifi-dhcp, 0 = not decided yet */
enum { LEO_NOTE_NONE, LEO_NOTE_STARTED, LEO_NOTE_AFTER_CRASH, LEO_NOTE_NO_RECORD, LEO_NOTE_FORCED, LEO_NOTE_OFF, LEO_NOTE_NOT_THERE, LEO_NOTE_END };
enum { LEO_FORCED_NOT, LEO_FORCED_ARGUMENT, LEO_FORCED_KEY };   /* leo_gpudesk=0; volume-up held while starting */
enum { LEO_GL_OFF, LEO_GL_WAITS, LEO_GL_STARTED, LEO_GL_DRAWS, LEO_GL_GOOD };
enum { LEO_HD2_FILES_LOST = 1 };                /* USB file transfer ran since the start and permanent storage is off */
struct leo_hd2_set { unsigned int version, key, value; };
struct leo_hd2_state {
	unsigned int version, have, on;         /* have: the switch works at this start; on: as it is now */
	unsigned int note, forced;
	unsigned int gpu, gpu_starts, gpu_backs;  /* gpu: LEO_GL_... ; starts and ways back since the phone started */
	unsigned int uptime;                    /* seconds */
	unsigned int flags;                     /* LEO_HD2_FILES_LOST */
	unsigned int spare[2];
};
/* the GPU's place in sector 0 of HD2SAVE.BIN, behind leo-save's boot counter (8 bytes); older programs write zeros there */
enum { LEO_RECORD_MAGIC = 0x31555047, LEO_RECORD_AT = 8 };
enum { LEO_RECORD_FINE, LEO_RECORD_TRYING, LEO_RECORD_SKIPPED };
struct leo_hd2_record { unsigned int magic, want, state, check; };
static inline unsigned int leo_hd2_record_sum(const struct leo_hd2_record *r) { return (r->magic ^ r->want * 0x01000193u ^ (r->state + 1u) * 0x9e3779b1u) + 0x5bd1e995u; }
static inline int leo_hd2_record_good(const struct leo_hd2_record *r)
{
	return r->magic == LEO_RECORD_MAGIC && !(r->want & ~(unsigned int)LEO_HD2_ALL) && r->state <= LEO_RECORD_SKIPPED && r->check == leo_hd2_record_sum(r);
}
#endif
