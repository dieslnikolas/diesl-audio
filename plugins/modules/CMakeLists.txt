# The shared modules as plugins of their own, built from the same code as AmpStack's blocks.
diesl_add_module_plugin(DieslGate NAME "Diesl Gate" MODULE diesl::GateModule HEADER modules/gate/GateModule.h
                        CODE Dgat CATEGORIES Fx Dynamics)
diesl_add_module_plugin(DieslComp NAME "Diesl Comp" MODULE diesl::CompModule HEADER modules/comp/CompModule.h
                        CODE Dcmp CATEGORIES Fx Dynamics)
diesl_add_module_plugin(DieslEQ NAME "Diesl EQ" MODULE diesl::EqModule HEADER modules/eq/EqModule.h
                        CODE Deqz CATEGORIES Fx EQ)
