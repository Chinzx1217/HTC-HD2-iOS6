"""apply.py check|write [my-lock]|undo [my-lock]   SpringBoard's library stays in for a fourth start, so that its own guard (crashcount.h, LOOP = 3) comes first:
that start runs without extras but keeps a dock of five and can say "Extras Paused". If it ends early too, the library goes. For the build after B28."""
import os
import sys
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(H)) + r'\wheel')
import apply as a  # noqa: E402
a.H, a.NEW = H, []
P = r'bsd\kern\kern_exec.c'
a.MARK = (P, b'LEO_SEARCH_ENDS')
a.EDITS = [
    (P, 'leo_search=0 or after three ends in a row within a minute', 'leo_search=0 or after four ends in a row within a minute'),
    (P, 'until the next boot after three early ends, then', 'until the next boot after four early ends, then'),
    (P, '#define LEO_SEARCH_EARLY 60\t/* seconds */\n',
     '#define LEO_SEARCH_EARLY 60\t/* seconds */\n'
     '#define LEO_SEARCH_ENDS 4\t/* one more than the library allows itself: after three it starts without its extras and says so */\n'),
    (P, 'else if (++leo_search_crashes >= 3) {', 'else if (++leo_search_crashes >= LEO_SEARCH_ENDS) {'),
]
if __name__ == '__main__':
    a.main()