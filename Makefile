SRC = CudaBrainSecp.cpp \
      CPU/Point.cpp \
      CPU/Int.cpp \
      CPU/IntMod.cpp \
      CPU/SECP256K1.cpp \

OBJDIR = obj

OBJET = $(addprefix $(OBJDIR)/, \
        GPU/GPUSecp.o \
        CPU/Point.o \
        CPU/Int.o \
        CPU/IntMod.o \
        CPU/SECP256K1.o \
        CudaBrainSecp.o \
)

# 75 para a RTX2060
CCAP      = 75
CXX       = g++-12
CXXCUDA   = /usr/bin/g++-12
CXXFLAGS  = -DWITHGPU -m64 -mssse3 -Wno-write-strings -O2 -I. -I/usr/local/cuda/include
LFLAGS    = -lgmp -lpthread -L/usr/local/cuda/lib64 -lcudart
NVCC      = /usr/bin/nvcc

#--------------------------------------------------------------------

$(OBJDIR)/GPU/GPUSecp.o: GPU/GPUSecp.cu
	$(NVCC) -allow-unsupported-compiler -gencode arch=compute_$(CCAP),code=sm_$(CCAP) --compile --compiler-options -fPIC -ccbin $(CXXCUDA) -m64 -O2 -I/usr/local/cuda/include -o $@ -c $<

$(OBJDIR)/%.o: %.cpp
	$(CXX) $(CXXFLAGS) -o $@ -c $<

$(OBJDIR)/CPU/%.o: CPU/%.cpp
	$(CXX) $(CXXFLAGS) -o $@ -c $<

all: clean CudaBrainSecp
	./CudaBrainSecp

CudaBrainSecp: $(OBJET)
	@echo Making CudaBrainSecp...
	$(CXX) $(OBJET) $(LFLAGS) -o CudaBrainSecp

$(OBJET): | $(OBJDIR) $(OBJDIR)/GPU $(OBJDIR)/CPU

$(OBJDIR):
	mkdir -p $(OBJDIR)

$(OBJDIR)/GPU:
	mkdir -p $(OBJDIR)/GPU

$(OBJDIR)/CPU:
	mkdir -p $(OBJDIR)/CPU

clean:
	@echo Cleaning...
	@rm -rf CudaBrainSecp obj || true
