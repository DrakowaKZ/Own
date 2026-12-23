# Scans

The scanned models, surfaces and the sky of zone 1 come from [Poly Haven](https://polyhaven.com) and are [CC0](https://polyhaven.com/license).
`bake.py` downloads them, makes light meshes and bakes snow on them; the sources are the keys of `SOURCES` and `SURFACES` in it.

Three more scripts run in Blender as a Python module (`pip install bpy pillow opencv-python-headless`) and turn real 3D scenes into pictures.
They use the same work folder and the same game folder:

- `boughs.py`: boughs of firs and of bare trees
- `facades.py`: walls of the panel houses with windows, frames, sills and joints
- `interiors.py`: the lit rooms behind the windows of the shops
