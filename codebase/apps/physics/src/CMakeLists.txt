###############################################################
#
# CMakeLists for cmake recursion
#
# dir: lrose-core/codebase/apps/physics/src
#
# written by script createCMakeLists.py
#
###############################################################

project (lrose-core)

# subdirectories

lrose_add_app(AverageFields)
lrose_add_app(CalcHumidity)
lrose_add_app(ModelDerive)
lrose_add_app(NegBuoyancy)
lrose_add_app(Pressure2Height)
lrose_add_app(ShearForLeadingEdge)
lrose_add_app(ThetaEAdvect)
lrose_add_app(TrendField)
lrose_add_app(VerticalAverage)
lrose_add_app(VerticalShear)

