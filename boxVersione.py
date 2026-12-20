# -*- coding: utf-8 -*-
"""[BOX] Versione del firmware del box e ora di compilazione.

Genera boxversione.h nella cartella di build, come gitVersion.py di
ESPuino: un header rigenerato a ogni compilazione invece di un define,
cosi' si ricompilano solo i file che lo includono e non tutto il progetto.

La versione si legge da `box_versione` nell'ambiente di PlatformIO
(firmware/config/platformio-override.ini); l'ora e' quella locale del
computer che compila. A ogni compilazione l'ora cambia, quindi due
firmware caricati sul box si distinguono anche con la stessa versione.
"""

import subprocess
from datetime import datetime
from pathlib import Path

Import("env")  # pylint: disable=undefined-variable

USCITA = Path(env.subst("$BUILD_DIR")) / "generated" / "boxversione.h"  # pylint: disable=undefined-variable

MODELLO = """#ifndef __BOX_VERSIONE_H__
#define __BOX_VERSIONE_H__
// Generato da boxVersione.py a ogni compilazione: non modificare.
constexpr const char boxVersione[] = "{versione}";
constexpr const char boxCompilato[] = "{compilato}";
constexpr const char boxCommit[] = "{commit}";
#endif
"""


def commit():
    try:
        return subprocess.check_output(
            ["git", "describe", "--always", "--dirty"], text=True, stderr=subprocess.PIPE
        ).strip()
    except (subprocess.CalledProcessError, OSError):
        return "sconosciuto"


try:
    versione = env.GetProjectOption("box_versione")  # pylint: disable=undefined-variable
except Exception:  # pylint: disable=broad-except
    versione = "sviluppo"
compilato = datetime.now().strftime("%d/%m/%Y %H:%M")
c = commit()
print(f'BOX: versione {versione}, compilata il {compilato} ({c}) -> {USCITA}')
USCITA.parent.mkdir(exist_ok=True, parents=True)
USCITA.write_text(MODELLO.format(versione=versione, compilato=compilato, commit=c))
env.Append(CPPPATH=USCITA.parent)  # pylint: disable=undefined-variable
