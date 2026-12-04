#ifndef BRINK_VITA_QA_H
#define BRINK_VITA_QA_H

#include "game.h"

void vita_qa_open(void);
void vita_qa_frame(const Game *game, float seconds, unsigned buttons, float x, float y);
void vita_qa_close(void);

#endif
