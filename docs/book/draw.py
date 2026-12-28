"""Draw the diagrams of the chapters as SVG files in img/."""

import draw_effects
import draw_engine
import draw_machine
from flat import IMG

if __name__ == "__main__":
    IMG.mkdir(exist_ok=True)
    for part in (draw_machine, draw_engine, draw_effects):
        for name, draw in part.DRAWINGS.items():
            (IMG / f"{name}.svg").write_text(draw())
