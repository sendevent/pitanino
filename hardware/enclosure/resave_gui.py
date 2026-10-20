"""Run by make.sh in the FreeCAD GUI (off-screen) after the headless build: a headless save
has no view data, and FreeCAD then opens every part hidden. This opens the file, shows all
but the speakers, saves it as the GUI would, and unfolds both groups in the tree."""
import os
import sys
import zipfile

import FreeCAD
import FreeCADGui

path = os.environ["ENC_FCSTD"]
HIDDEN = ("Speaker_",)
doc = FreeCAD.openDocument(path)
doc_name = doc.Name
for o in doc.Objects:
    o.ViewObject.Visibility = not o.Name.startswith(HIDDEN)
doc.save()
FreeCAD.closeDocument(doc.Name)

# The tree's unfolded state is not scriptable: patch it into the saved GUI data
tmp = path + ".tmp"
with zipfile.ZipFile(path) as zin, zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED) as zout:
    for item in zin.infolist():
        data = zin.read(item.filename)
        if item.filename == "GuiDocument.xml":
            gui = data.decode()
            exp = f'<Expand name="{doc_name}">\n<Expand name="Wood"/>\n<Expand name="Reference"/>\n</Expand>'
            gui = gui.replace("<Expand />", exp, 1).replace("<Expand/>", exp, 1)
            data = gui.encode()
        zout.writestr(item, data)
os.replace(tmp, path)
print("gui resave: visible all but the speakers, groups unfolded")
FreeCADGui.getMainWindow().close()
