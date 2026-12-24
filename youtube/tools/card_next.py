"""card_next.py TARGET [--write]   card_app.py, unchanged, but with the app of the next build, youtube\\out\\next\\YouTube.app. Only for the emulator's card until that build is released."""
import os

P = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'card_app.py')
OLD, NEW = r"W + r'\youtube\out\YouTube.app'", r"W + r'\youtube\out\next\YouTube.app'"
text = open(P, encoding='utf-8').read()
assert text.count(OLD) == 1
exec(compile(text.replace(OLD, NEW), P, 'exec'))
