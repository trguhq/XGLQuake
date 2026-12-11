/* XGLQuake standalone benchmark. GPL-2.0-or-later; see COPYING.
 *
 * The version, and nothing else, so that a new one compiles these few lines
 * and links: no other file is compiled again for it.
 *
 * The last part goes up by one before every push that changes xglbench's
 * code; a push that changes only its documents (README.md, cgsix.md)
 * leaves it as it is. After 99 it returns to 0 and the middle part goes
 * up, as XGLQuake's does (0.1.99, then 0.2.0): 0.9.9, 0.9.10, ... 0.9.99,
 * then 0.10.0. */
#include "xglbench.h"

const char xb_version[] = "0.9.75";
