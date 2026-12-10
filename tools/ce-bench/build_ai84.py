"""Build stock TI-84 Plus CE programs AI84 and AIKEY with optional offline history."""
import argparse
import itertools
import json
import string
import textwrap
from pathlib import Path

from tivars import TI_84PCE, TIProgram

WIDTH = 26
CHOICES = ["Ask a question", "Chat history", "Take Picture", "Ask about photo",
           "WiFi setup", "Forget WiFi", "Link status"]
KEYS = {"up": 25, "down": 34, "left": 24, "right": 26, "enter": 105, "clear": 45,
        "5": 83, "2": 93, "4": 82, "6": 84}


class Screens:
    def __init__(self):
        alphabet = string.ascii_uppercase + string.digits
        self.ids = (a + b for a, b in itertools.product(alphabet, repeat=2))
        self.lines = []

    def label(self):
        try:
            return next(self.ids)
        except StopIteration:
            raise ValueError("History needs more screens than the calculator supports") from None

    def screen(self, label, rows, actions, unexpected=None):
        """Draw once, then poll its keys without altering any named calculator variable."""
        poll = self.label()
        self.lines.extend(["Lbl " + label, "ClrHome"])
        for row, message in rows.items():
            if len(message) > WIDTH or '"' in message or '\n' in message:
                raise ValueError(f"Invalid calculator display line: {message!r}")
            if message:
                self.lines.append(f'Output({row},1,"{message}")')
        self.lines.extend(["Lbl " + poll, "getKey"])
        for key, destination in actions.items():
            self.lines.extend([f"If Ans={KEYS[key]}", "Goto " + destination])
        if unexpected is not None:
            self.lines.extend(["If Ans", "Goto " + unexpected])
        self.lines.append("Goto " + poll)


def normalize(text):
    translations = {'"': "'", '“': "'", '”': "'", '’': "'", '‘': "'", '≤': '<=',
                    '≥': '>=', '≠': '!=', '×': '*', '÷': '/', '−': '-', '–': '-',
                    '—': '-', '²': '^2', '³': '^3', 'π': 'pi', '√': 'sqrt',
                    '\t': ' ', '\r': ''}
    text = text.translate(str.maketrans(translations))
    # Represent symbols outside this stock font instead of dropping a conversation.
    safe = set(string.ascii_letters + string.digits + " .,?!+*/^=()':<>;%[]-\n")
    return ''.join(ch if ch in safe else f'[U+{ord(ch):04X}]' for ch in text)


def wrap_text(text):
    return [line for para in normalize(text).split('\n')
            for line in (textwrap.wrap(para, WIDTH, break_on_hyphens=False) or [''])]


def handoff(ui, index, label, back):
    lines = ["Lbl " + label, "ClrHome"]
    if index == 0:
        confirmed = ui.label()
        lines.extend([f'Menu("USE STR9 FOR PROMPT?","CONTINUE",{confirmed},"BACK",{back})',
                      "Lbl " + confirmed, 'Input "QUESTION? ",Str9'])
    # Keep the OS completion message below the two machine-readable rows.
    advance = 'Disp ' + ','.join(['" "'] * 8)
    if index == 2:
        # TI-OS returns to the home prompt while the Mac prepares the first image.
        # Keep the idle cursor below the two rows used by the camera relay.
        return [*lines, advance, 'Output(1,1,"Camera")',
                'Output(3,1,"Opening viewfinder...")', "Stop"]
    lines.extend(['ClrHome', advance, 'Output(1,1,"AI84 LINK REQUEST")',
                  f'Output(2,1,"{CHOICES[index]}")', 'Output(4,1,"Waiting for Mac USB bench")',
                  'Output(5,1,"Open AIMSG for the reply")',
                  'Output(6,1,"84.8484.8484.84")', f'Output(7,{index + 1},"8")', 'Stop'])
    return lines


def ai_source(history, linked=False):
    ui = Screens()
    home = [ui.label() for _ in CHOICES]
    detail = [ui.label() for _ in CHOICES]
    quit_label = ui.label()
    if linked:
        # The TI-OS menu accepts both physical arrow keys and DirectUSB key events.
        # Route each existing back destination to the same menu.
        ui.lines.extend("Lbl " + label for label in home)
        choices = [f'"{name}",{label}' for name, label in zip(CHOICES, detail)]
        choices.append(f'"Exit",{quit_label}')
        ui.lines.append('Menu("AI84",' + ",".join(choices) + ")")
    else:
        for i, current in enumerate(home):
            rows = {1: 'AI84', 10: 'ENTER pick  CLEAR exit'}
            for j, name in enumerate(CHOICES):
                rows[j + 2] = ('>' if i == j else ' ') + name
            ui.screen(current, rows, {'up': home[(i-1) % len(home)], 'down': home[(i+1) % len(home)],
                                     'enter': detail[i], 'clear': quit_label})

    for i in (0, 2, 3, 4, 5, 6):
        if linked:
            ui.lines.extend(handoff(ui, i, detail[i], home[i]))
            continue
        rows = {1: CHOICES[i], 3: 'Offline calculator menu', 4: 'No live XIAO link.', 10: 'ENTER or CLEAR back'}
        if i == 5:
            rows[6] = 'WiFi settings unchanged.'
        ui.screen(detail[i], rows, {'enter': home[i], 'clear': home[i]})

    if not history:
        ui.screen(detail[1], {1: 'Chat history', 3: 'No saved conversations.',
                              10: 'ENTER or CLEAR back'}, {'enter': home[1], 'clear': home[1]})
    else:
        indices = [detail[1]] + [ui.label() for _ in history[1:]]
        for i, entry in enumerate(history):
            if not isinstance(entry, dict) or not all(isinstance(entry.get(k), str) and entry[k].strip()
                                                      for k in ('question', 'answer')):
                raise ValueError('Each history entry must have nonempty question and answer strings')
            question = wrap_text(entry['question'])
            body = ['Question', *question, '', 'Answer', *wrap_text(entry['answer'])]
            pages = [body[k:k+7] for k in range(0, len(body), 7)]
            views = [ui.label() for _ in pages]
            ui.screen(indices[i], {1: f'Chat history {i+1}/{len(history)}',
                                   **{j+3: line for j, line in enumerate(question[:4])},
                                   9: 'UP/DOWN browse  ENTER read', 10: 'CLEAR back'},
                      {'up': indices[max(0, i-1)], 'down': indices[min(len(indices)-1, i+1)],
                       'enter': views[0], 'clear': home[1]})
            for j, page in enumerate(pages):
                ui.screen(views[j], {1: f'Chat {i+1}   Page {j+1}/{len(pages)}',
                                     **{k+2: line for k, line in enumerate(page)},
                                     10: 'UP/DOWN page  CLEAR back'},
                          {'up': views[max(0, j-1)], 'down': views[min(len(views)-1, j+1)],
                           'clear': indices[i]})
    ui.lines.extend(['Lbl ' + quit_label, 'ClrHome', 'Return'])
    return '\n'.join(ui.lines)


def response_source(text):
    ui = Screens()
    body = wrap_text(text.strip())
    pages = [body[k:k+7] for k in range(0, len(body), 7)]
    views = [ui.label() for _ in pages]
    done = ui.label()
    for i, page in enumerate(pages):
        last = i + 1 == len(pages)
        rows = {1: f'Response  {i+1}/{len(pages)}',
                **{k+2: line for k, line in enumerate(page)},
                10: 'ENTER menu  CLEAR menu' if last else 'ENTER next  CLEAR menu'}
        ui.screen(views[i], rows, {'up': views[max(0, i-1)],
                                   'down': views[min(len(views)-1, i+1)],
                                   'enter': done if last else views[i+1], 'clear': done})
    ui.lines.extend(['Lbl ' + done, 'prgmAI84', 'Return'])
    return '\n'.join(ui.lines)


def shortcut_source():
    ui = Screens()
    stages = [ui.label() for _ in range(6)]
    first, launch, done = stages[0], stages[-1], ui.label()
    for i, key in enumerate(("5", "2", "4", "6", "enter")):
        actions = {key: stages[i+1], 'clear': done}
        if i:
            actions['5'] = stages[1]
        rows = {1: 'AI84 launch pad', 3: 'Press 5246 then ENTER.', 10: 'CLEAR exit'}
        ui.screen(stages[i], rows, actions, unexpected=first if i else None)
    ui.lines.extend(['Lbl ' + launch, 'prgmAI84', 'Lbl ' + done, 'ClrHome', 'Return'])
    return '\n'.join(ui.lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, required=True, help='New or empty output directory')
    parser.add_argument('--history', type=Path, help='Optional JSON array of question / answer objects')
    parser.add_argument('--linked', action='store_true',
                        help='Hand off actions to the Mac relay. Question input overwrites TI-OS Str9.')
    parser.add_argument('--response', type=Path, help='Also build AIMSG from a UTF-8 plain-text reply')
    args = parser.parse_args()
    history = json.loads(args.history.read_text()) if args.history else []
    if not isinstance(history, list):
        parser.error('History must be a JSON array')
    programs = {}
    sources = [('AI84', ai_source(history, args.linked)), ('AIKEY', shortcut_source())]
    if args.response:
        sources.append(('AIMSG', response_source(args.response.read_text(encoding='utf-8'))))
    for name, source in sources:
        p = TIProgram(name=name)
        p.load_string(source, model=TI_84PCE)
        if len(p.data) > 60000:
            raise ValueError('History exceeds the 60000-byte build limit; use fewer entries')
        programs[name] = p
    args.out.mkdir(parents=True, exist_ok=True)
    if any((args.out / (name + '.8xp')).exists() for name in programs):
        parser.error('Choose a new output directory to preserve previous builds')
    for name, program in programs.items():
        path = args.out / (name + '.8xp')
        program.save(str(path), model=TI_84PCE)
        print(path)


if __name__ == '__main__':
    main()
