# Run the focused C++ regression tests with: make -C tests
sources := ../Code/Source/desert.cpp ../Code/Source/desert-flow.cpp ../Code/Source/desert-simulation.cpp

.PHONY: test transport-event ordered-terrain-batches
test: transport-event ordered-terrain-batches
	@set -eu; \
	out=$$(mktemp -d); \
	trap 'rm -rf -- "$$out"' EXIT; \
	$(CXX) -std=c++14 -fopenmp -I../Code/Include $(CPPFLAGS) $(CXXFLAGS) \
		sediment-flow.cpp $(sources) $(LDFLAGS) $(LDLIBS) -o "$$out/sediment-flow"; \
	"$$out/sediment-flow"; \
	printf '%s\n' 'PASS: diagonal sediment-flow weighting'; \
	$(CXX) -std=c++14 -fopenmp -I../Code/Include $(CPPFLAGS) $(CXXFLAGS) \
		obj-normals.cpp $(sources) $(LDFLAGS) $(LDLIBS) -o "$$out/obj-normals"; \
	(cd "$$out" && ./obj-normals); \
	printf '%s\n' 'PASS: OBJ normal axes and face winding'; \
	$(CXX) -std=c++14 -fopenmp -I../Code/Include $(CPPFLAGS) $(CXXFLAGS) \
		serial-terrain-step.cpp $(sources) $(LDFLAGS) -Wl,--wrap=rand $(LDLIBS) -o "$$out/serial-terrain-step"; \
	OMP_DYNAMIC=FALSE OMP_THREAD_LIMIT=8 "$$out/serial-terrain-step"; \
	printf '%s\n' 'PASS: serial terrain attempts and maintenance cadence'; \
	$(CXX) -std=c++14 -fopenmp -I../Code/Include $(CPPFLAGS) $(CXXFLAGS) \
		world-wrap.cpp $(sources) $(LDFLAGS) $(LDLIBS) -o "$$out/world-wrap"; \
	"$$out/world-wrap"; \
	printf '%s\n' 'PASS: world wrapping and shifted terrain samples'; \
	$(CXX) -std=c++14 -fopenmp -I../Code/Include $(CPPFLAGS) $(CXXFLAGS) \
		saltation.cpp $(sources) $(LDFLAGS) -Wl,--wrap=rand $(LDLIBS) -o "$$out/saltation"; \
	"$$out/saltation"; \
	printf '%s\n' 'PASS: saltation deposits exactly once and conserves sand'

transport-event:
	@set -eu; \
	out=$$(mktemp -d); \
	trap 'rm -rf -- "$$out"' EXIT; \
	$(CXX) -std=c++14 -fopenmp -I../Code/Include $(CPPFLAGS) $(CXXFLAGS) \
		transport-event.cpp $(sources) $(LDFLAGS) -Wl,--wrap=rand $(LDLIBS) -o "$$out/transport-event"; \
	"$$out/transport-event"; \
	printf '%s\n' 'PASS: whole transport event, local replay, and serial maintenance'

ordered-terrain-batches:
	@set -eu; \
	out=$$(mktemp -d); \
	trap 'rm -rf -- "$$out"' EXIT; \
	$(CXX) -std=c++14 -fopenmp -I../Code/Include $(CPPFLAGS) $(CXXFLAGS) \
		ordered-terrain-batches.cpp $(sources) $(LDFLAGS) $(LDLIBS) -o "$$out/ordered-terrain-batches"; \
	OMP_DYNAMIC=FALSE OMP_THREAD_LIMIT=8 timeout 15s "$$out/ordered-terrain-batches"; \
	printf '%s\n' 'PASS: ordered terrain conflicts, replay, overlap, and maintenance'
