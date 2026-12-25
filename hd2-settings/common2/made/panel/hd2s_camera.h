/* The logic of the page "Camera", without UIKit: tested on the PC. Own code. */
#ifndef HD2S_CAMERA_H
#define HD2S_CAMERA_H
#include "leo_camtest.h"
/* what the page does next while a test runs */
enum { CAM_DO_WAIT, CAM_DO_START, CAM_DO_ASK, CAM_DO_PICTURE, CAM_DO_DONE, CAM_DO_END };
/* *value: for CAM_DO_START the value of LEO_CK_START; for CAM_DO_ASK the step. first = this test has not started a step yet;
 * sure = the user has read the warning in this test */
int hd2s_camera_next(const struct leo_camtest_state *s, int first, int sure, unsigned int *value);
/* the polarity for the test picture: one with the exact size before one without, one not tried before one that failed; -1 = none */
int hd2s_camera_edge(const struct leo_camtest_state *s);
/* the word in the row of a step */
enum { CAM_W_NOTHING, CAM_W_RUNS, CAM_W_GOOD, CAM_W_FAILED, CAM_W_LEFT, CAM_W_STOPPED, CAM_W_END };
int hd2s_camera_word(const struct leo_camtest_state *s, unsigned int step);
/* may "Start Test" be tapped? */
int hd2s_camera_ready(const struct leo_camtest_state *s);
unsigned int hd2s_camera_sum(const unsigned char *raw, unsigned int bytes);
/* the test picture, upright and in half size, as a BMP file. Order of the colours and direction are taken from the Linux driver, not yet seen */
enum { CAM_BMP_W = 240, CAM_BMP_H = 324, CAM_BMP_BYTES = 54 + CAM_BMP_W * CAM_BMP_H * 3 };
void hd2s_camera_picture(const unsigned char *raw, unsigned char *bmp);
#endif
