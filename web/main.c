/* ParlorNet Play for the web: the program's start. The JavaScript glue (pn_web.js) sets up the canvas and its
 * events and calls the core's pn_start(); the runtime stays alive after main returns. */
void pn_web_start(void);

int main(void) {
    pn_web_start();
    return 0;
}
