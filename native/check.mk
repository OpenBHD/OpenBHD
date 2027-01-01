CXXFLAGS += -std=c++17 -pthread -O1 -g -ffp-contract=off -fno-omit-frame-pointer -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all
objects := $(addprefix $(out)/,runtime.o events.o routes.o landscape.o wac.o world.o)
units := front_menu audio mesh_clip coop_wire item_capacity display_options group_order cinematics save_slots retail_save save_file mission_fx debrief banked_view footprint night_vision fires gunner emplacements ramp rockets fastrope script event_dialogue occlusion rigid material curvature terrain shadows flotation wildlife grass lamps patrol hands navigator combat lifecycle impact gunfire people actor dialogue skinned motion held water sky briefing event wac route hud command carriage

.PHONY: all
all: $(out)/mission_check $(out)/trace_save $(out)/compare_events $(out)/checkpoint $(out)/scene $(out)/tests $(out)/check $(addprefix $(out)/,$(units))

$(out)/%.o: %.cpp
	$(CXX) $(CXXFLAGS) $(deps) -c $< -o $@

$(out)/check: main.cpp $(out)/runtime.o
	$(CXX) $(CXXFLAGS) $(deps) $(filter %.cpp %.o,$^) -o $@

$(out)/tests: tests.cpp $(out)/runtime.o $(out)/landscape.o
	$(CXX) $(CXXFLAGS) $(deps) $(filter %.cpp %.o,$^) -o $@

$(out)/mission_check: tools/mission_check.cpp $(objects)
	$(CXX) $(CXXFLAGS) $(deps) $(filter %.cpp %.o,$^) -o $@

$(out)/trace_launcher: tools/trace_launcher.cpp $(out)/scene.o $(objects)
	$(CXX) $(CXXFLAGS) $(deps) $(filter %.cpp %.o,$^) -o $@

$(out)/trace: trace.cpp $(out)/scene.o $(objects)
	$(CXX) $(CXXFLAGS) $(deps) $(filter %.cpp %.o,$^) -o $@

$(out)/trace_save: trace_save.cpp $(out)/scene.o $(objects)
	$(CXX) $(CXXFLAGS) $(deps) $(filter %.cpp %.o,$^) -o $@

$(out)/compare_events: compare_events.cpp $(out)/scene.o $(objects)
	$(CXX) $(CXXFLAGS) $(deps) $(filter %.cpp %.o,$^) -o $@

$(out)/checkpoint: checkpoint_tests.cpp $(out)/scene.o $(objects)
	$(CXX) $(CXXFLAGS) $(deps) $(filter %.cpp %.o,$^) -o $@

$(out)/scene: scene_tests.cpp $(out)/scene.o $(objects)
	$(CXX) $(CXXFLAGS) $(deps) $(filter %.cpp %.o,$^) -o $@

$(out)/%: %_tests.cpp $(objects)
	$(CXX) $(CXXFLAGS) $(deps) $(filter %.cpp %.o,$^) -o $@

# Track headers for repeated builds in a persistent QA directory.
deps = -MMD -MP -MF $@.d -MT $@
-include $(wildcard $(out)/*.d)
