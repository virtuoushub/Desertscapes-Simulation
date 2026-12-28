# Run the focused C++ regression tests with: make -C tests
sources := ../Code/Source/desert.cpp ../Code/Source/desert-flow.cpp ../Code/Source/desert-simulation.cpp

.PHONY: test
test:
	@set -eu; \
	out=$$(mktemp -d); \
	trap 'rm -rf -- "$$out"' EXIT; \
	$(CXX) -std=c++14 -fopenmp -I../Code/Include $(CPPFLAGS) $(CXXFLAGS) \
		sediment-flow.cpp $(sources) $(LDFLAGS) $(LDLIBS) -o "$$out/sediment-flow"; \
	"$$out/sediment-flow"; \
	printf '%s\n' 'PASS: diagonal sediment-flow weighting'
