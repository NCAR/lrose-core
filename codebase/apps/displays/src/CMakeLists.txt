###############################################################
#
# CMakeLists for cmake recursion
#
# dir: lrose-core/codebase/apps/displays/src
#
# written by script createCMakeLists.py
#
###############################################################

project (lrose-core)

# subdirectories

lrose_add_app(CiddParams2JazzXml)
lrose_add_app(HawkEdit REQUIRES QT)
lrose_add_app(HawkEye REQUIRES QT)
lrose_add_app(IpsEye REQUIRES QT)
lrose_add_app(Lucid REQUIRES QT)
lrose_add_app(MapCircles)
lrose_add_app(MapGrid)
lrose_add_app(OverlayCreate)
lrose_add_app(Rview REQUIRES X11)
lrose_add_app(Shape2Map)
lrose_add_app(ShapeAscii2Map)
lrose_add_app(ShapeGridPt2Mdv)
lrose_add_app(Sprite REQUIRES QT)
lrose_add_app(TimeHist REQUIRES X11)
lrose_add_app(fix_map)
lrose_add_app(shapefile2Mapfile REQUIRES X11)
lrose_add_app(toneDownColorscale)

