"""Run by make.sh in the FreeCAD GUI (off-screen) after the headless build: a headless save
has no view data, and FreeCAD then opens every part hidden. This opens the file, shows all
but the speakers and the ears, unfolds both groups in the tree, and saves it as the GUI would."""
import os

import FreeCAD
import FreeCADGui
from PySide import QtWidgets

path = os.environ["ENC_FCSTD"]
HIDDEN = ("Speaker_", "Ear_")
doc = FreeCAD.openDocument(path)
for o in doc.Objects:
    o.ViewObject.Visibility = not o.Name.startswith(HIDDEN)
unfolded = []
for tree in FreeCADGui.getMainWindow().findChildren(QtWidgets.QTreeWidget):
    it = QtWidgets.QTreeWidgetItemIterator(tree)
    while it.value():
        item = it.value()
        if item.text(0) in (doc.Label, "Wood", "Reference"):
            item.setExpanded(True)
            unfolded.append(item.text(0))
        it += 1
doc.save()
print("gui resave: visible all but the speakers and the ears; unfolded", sorted(set(unfolded)))
FreeCADGui.getMainWindow().close()
