Desertscapes Simulation — Repository overview                                                                                                                                
                                                                                                                                                                              
 1. What this repository does                                                                                                                                                 
                                                                                                                                                                              
 This is a C++ research implementation of wind-driven desert terrain simulation, based on the 2019 Computer Graphics Forum paper Desertscapes Simulation by Paris et al.      
                                                                                                                                                                              
 It simulates how wind, sand transport, erosion, gravity, and vegetation interact to produce desert landforms.                                                                
                                                                                                                                                                              
 The program is a standalone, offline simulation that generates grayscale elevation maps (heightmaps), rather than an interactive 3D application.                             
                                                                                                                                                                              
 It includes four example scenarios:                                                                                                                                          
                                                                                                                                                                              
 ┌──────────────────┬─────────────────────────────────────────────────┬──────────────────┬────────────────┐                                                                   
 │ Scenario         │ Formation mechanism                             │ Simulation steps │ Example output │                                                                   
 ├──────────────────┼─────────────────────────────────────────────────┼──────────────────┼────────────────┤                                                                   
 │ Transverse dunes │ Medium-to-high sand supply and directional wind │ 300              │ transverse.jpg │                                                                   
 ├──────────────────┼─────────────────────────────────────────────────┼──────────────────┼────────────────┤                                                                   
 │ Barchan dunes    │ Low sand supply and stronger wind               │ 300              │ barchan.jpg    │                                                                   
 ├──────────────────┼─────────────────────────────────────────────────┼──────────────────┼────────────────┤                                                                   
 │ Yardangs         │ Wind-driven bedrock abrasion                    │ 600              │ yardangs.jpg   │                                                                   
 ├──────────────────┼─────────────────────────────────────────────────┼──────────────────┼────────────────┤                                                                   
 │ Nabkha           │ Sand accumulation influenced by vegetation      │ 300              │ nabkha.jpg     │                                                                   
 └──────────────────┴─────────────────────────────────────────────────┴──────────────────┴────────────────┘                                                                   
                                                                                                                                                                              
 The repository is a simplified, independently rewritten implementation of the research, not the original code used to produce the paper's figures. Interactive tools,        
 complex wind scenarios, and wind roses are not included.                                                                                                                     
                                                                                                                                                                              
 2. Repository structure                                                                                                                                                      
                                                                                                                                                                              
 The codebase is relatively small: four C++ source files and five headers, one of which is a bundled third-party image-writing library.                                       
                                                                                                                                                                              
 ```text                                                                                                                                                                      
   Desertscapes-Simulation/                                                                                                                                                   
   ├── README.md                     Project background and build instructions                                                                                                
   ├── LICENSE                                                                                                                                                                
   ├── representative.png                                                                                                                                                     
   │                                                                                                                                                                          
   ├── Code/                                                                                                                                                                  
   │   ├── Include/                                                                                                                                                           
   │   │   ├── desert.h              Core simulation class and parameters                                                                                                     
   │   │   ├── basics.h              Grids, scalar fields, bounding boxes, RNG                                                                                                
   │   │   ├── vec.h                 Vector mathematics and math utilities                                                                                                    
   │   │   ├── noise.h               Perlin noise and fractal noise                                                                                                           
   │   │   └── stb_image_write.h     Third-party image exporter                                                                                                               
   │   │                                                                                                                                                                      
   │   └── Source/                                                                                                                                                            
   │       ├── main.cpp              Application entry point and scenarios                                                                                                    
   │       ├── desert.cpp            Initialization and file export                                                                                                           
   │       ├── desert-simulation.cpp Main wind and sediment simulation                                                                                                        
   │       └── desert-flow.cpp       Slope stabilization and material flow                                                                                                    
   │                                                                                                                                                                          
   ├── G++/                                                                                                                                                                   
   │   ├── Makefile                  Linux build entry point                                                                                                                  
   │   ├── Desertscape.make          Compilation and linking rules                                                                                                            
   │   └── premake4.lua              Build configuration generator                                                                                                            
   │                                                                                                                                                                          
   ├── VS2017/                       Visual Studio solutions                                                                                                                  
   ├── VS2019/                                                                                                                                                                
   ├── VS2022/                                                                                                                                                                
   │                                                                                                                                                                          
   ├── Results/                      Four pre-generated heightmaps                                                                                                            
   └── .devcontainer/                Development environment files                                                                                                            
 ```                                                                                                                                                                          
                                                                                                                                                                              
 Almost all the interesting application logic is inside Code/. You can initially ignore the platform-specific build directories and bundled image library.                    
                                                                                                                                                                              
 3. Architecture and data model                                                                                                                                               
                                                                                                                                                                              
 The simulation centers on a single class, DuneSediment, declared in Code/Include/desert.h.                                                                                   
                                                                                                                                                                              
 Its implementation is split across three .cpp files according to responsibility.                                                                                             
                                                                                                                                                                              
 ```text                                                                                                                                                                      
                           main.cpp                                                                                                                                           
                               │                                                                                                                                              
                               ▼                                                                                                                                              
                         DuneSediment                                                                                                                                         
                           desert.h                                                                                                                                           
                               │                                                                                                                                              
               ┌───────────────┼────────────────┐                                                                                                                             
               ▼               ▼                ▼                                                                                                                             
           desert.cpp    desert-simulation.cpp  desert-flow.cpp                                                                                                               
           ──────────    ────────────────────   ───────────────                                                                                                               
           Initialize    Wind calculation       Slope checks                                                                                                                  
           Configure     Sand transport         Sand avalanches                                                                                                               
           Export JPG    Deposition             Bedrock stability                                                                                                             
           Export OBJ    Abrasion                                                                                                                                             
                         Vegetation                                                                                                                                           
                               │                                                                                                                                              
                               ▼                                                                                                                                              
                     basics.h / vec.h / noise.h                                                                                                                               
 ```                                                                                                                                                                          
                                                                                                                                                                              
 ### Terrain representation                                                                                                                                                   
                                                                                                                                                                              
 The terrain is represented by three 256 × 256 scalar fields:                                                                                                                 
                                                                                                                                                                              
 ┌────────────┬───────────────────────────────────────────────┐                                                                                                               
 │ Field      │ Purpose                                       │                                                                                                               
 ├────────────┼───────────────────────────────────────────────┤                                                                                                               
 │ bedrock    │ Elevation of the underlying solid rock        │                                                                                                               
 ├────────────┼───────────────────────────────────────────────┤                                                                                                               
 │ sediments  │ Thickness of accumulated sand                 │                                                                                                               
 ├────────────┼───────────────────────────────────────────────┤                                                                                                               
 │ vegetation │ Vegetation presence or influence, from 0 to 1 │                                                                                                               
 └────────────┴───────────────────────────────────────────────┘                                                                                                               
                                                                                                                                                                              
 The resulting surface elevation is simply:                                                                                                                                   
                                                                                                                                                                              
 ```cpp                                                                                                                                                                       
   height = bedrock + sediments;                                                                                                                                              
 ```                                                                                                                                                                          
                                                                                                                                                                              
 This is implemented in DuneSediment::Height().                                                                                                                               
                                                                                                                                                                              
 The model also stores wind direction and strength, cell size, sediment transport quantities, and slope thresholds.                                                           
                                                                                                                                                                              
 This layered representation is the most important concept to understand before reading the simulation algorithms.                                                            
                                                                                                                                                                              
 4. Main entry points                                                                                                                                                         
                                                                                                                                                                              
 ### Application entry point — main()                                                                                                                                         
                                                                                                                                                                              
 Code/Source/main.cpp:18                                                                                                                                                      
                                                                                                                                                                              
 This is the best place to start. The entire application is only 57 lines long.                                                                                               
                                                                                                                                                                              
 Each scenario follows the same pattern:                                                                                                                                      
                                                                                                                                                                              
 ```cpp                                                                                                                                                                       
   DuneSediment dune = DuneSediment(                                                                                                                                          
       Box2D(Vector2(0), Vector2(256)),                                                                                                                                       
       3.0,                                                                                                                                                                   
       5.0,                                                                                                                                                                   
       Vector2(3, 0)                                                                                                                                                          
   );                                                                                                                                                                         
                                                                                                                                                                              
   for (int i = 0; i < 300; i++)                                                                                                                                              
       dune.SimulationStepMultiThreadAtomic();                                                                                                                                
                                                                                                                                                                              
   dune.ExportJPG("transverse.jpg");                                                                                                                                          
 ```                                                                                                                                                                          
                                                                                                                                                                              
 The constructor arguments specify:                                                                                                                                           
                                                                                                                                                                              
 - The simulation's spatial bounding box.                                                                                                                                     
 - Minimum initial sediment thickness.                                                                                                                                        
 - Maximum initial sediment thickness.                                                                                                                                        
 - The base wind vector.                                                                                                                                                      
                                                                                                                                                                              
 Additional behaviors are enabled through:                                                                                                                                    
                                                                                                                                                                              
 ```cpp                                                                                                                                                                       
   dune.SetAbrasionMode(true);                                                                                                                                                
   dune.SetVegetationMode(true);                                                                                                                                              
 ```                                                                                                                                                                          
                                                                                                                                                                              
 There is no command-line argument parser or external configuration file. The scenarios are configured directly in main.cpp.                                                  
                                                                                                                                                                              
 ### Simulation iteration — SimulationStepMultiThreadAtomic()                                                                                                                 
                                                                                                                                                                              
 Code/Source/desert-simulation.cpp:20                                                                                                                                         
                                                                                                                                                                              
 This is the high-level simulation loop.                                                                                                                                      
                                                                                                                                                                              
 Each call:                                                                                                                                                                   
                                                                                                                                                                              
 1. Performs nx × ny randomized simulation events.                                                                                                                            
 2. Uses OpenMP directives to express parallel execution.                                                                                                                     
 3. Calls EndSimulationStep() for periodic maintenance.                                                                                                                       
                                                                                                                                                                              
 At the default resolution, one iteration represents 65,536 attempted transport events.                                                                                       
                                                                                                                                                                              
 ### Core algorithm — SimulationStepWorldSpace()                                                                                                                              
                                                                                                                                                                              
 Code/Source/desert-simulation.cpp:59                                                                                                                                         
                                                                                                                                                                              
 This is arguably the most important function in the repository. It implements an individual sand transport event.                                                            
                                                                                                                                                                              
 ```text                                                                                                                                                                      
   Select a random terrain cell                                                                                                                                               
              │                                                                                                                                                               
              ▼                                                                                                                                                               
   Calculate local wind                                                                                                                                                       
              │                                                                                                                                                               
              ▼                                                                                                                                                               
   Check sand availability, wind shadow and vegetation                                                                                                                        
              │                                                                                                                                                               
              ▼                                                                                                                                                               
   Lift a quantity of sand                                                                                                                                                    
              │                                                                                                                                                               
              ▼                                                                                                                                                               
   Move downwind ────────┐                                                                                                                                                    
              │          │                                                                                                                                                    
              ▼          │                                                                                                                                                    
   Apply abrasion        │                                                                                                                                                    
              │          │                                                                                                                                                    
              ▼          │                                                                                                                                                    
   Try deposition        │                                                                                                                                                    
              │          │                                                                                                                                                    
              ├── Bounce ┘  (up to 3 hops)                                                                                                                                    
              │                                                                                                                                                               
              ▼                                                                                                                                                               
   Redistribute nearby sand                                                                                                                                                   
              │                                                                                                                                                               
              ▼                                                                                                                                                               
   Stabilize source and destination slopes                                                                                                                                    
 ```                                                                                                                                                                          
                                                                                                                                                                              
 The function combines several physical processes:                                                                                                                            
                                                                                                                                                                              
 ┌─────────────────────────────────────┬────────────────────────────┐                                                                                                         
 │ Process                             │ Implementation             │                                                                                                         
 ├─────────────────────────────────────┼────────────────────────────┤                                                                                                         
 │ Saltation — sand jumping downwind   │ SimulationStepWorldSpace() │                                                                                                         
 ├─────────────────────────────────────┼────────────────────────────┤                                                                                                         
 │ Reptation — local sand displacement │ PerformReptationOnCell()   │                                                                                                         
 ├─────────────────────────────────────┼────────────────────────────┤                                                                                                         
 │ Wind acceleration over slopes       │ ComputeWindAtCell()        │                                                                                                         
 ├─────────────────────────────────────┼────────────────────────────┤                                                                                                         
 │ Shelter behind terrain features     │ IsInShadow()               │                                                                                                         
 ├─────────────────────────────────────┼────────────────────────────┤                                                                                                         
 │ Bedrock erosion                     │ PerformAbrasionOnCell()    │                                                                                                         
 ├─────────────────────────────────────┼────────────────────────────┤                                                                                                         
 │ Periodic world boundaries           │ SnapWorld()                │                                                                                                         
 └─────────────────────────────────────┴────────────────────────────┘                                                                                                         
                                                                                                                                                                              
 ### Terrain stabilization                                                                                                                                                    
                                                                                                                                                                              
 Code/Source/desert-flow.cpp                                                                                                                                                  
                                                                                                                                                                              
 This file models gravity-driven movement of material when slopes become too steep.                                                                                           
                                                                                                                                                                              
 It examines the eight neighboring cells and redistributes material toward lower neighbors when the slope exceeds the material's angle of repose.                             
                                                                                                                                                                              
 The main functions are:                                                                                                                                                      
                                                                                                                                                                              
 - CheckSedimentFlowRelative() — determines where sand can flow.                                                                                                              
 - StabilizeSedimentRelative() — redistributes unstable sand.                                                                                                                 
 - CheckBedrockFlowRelative() — calculates unstable rock slopes.                                                                                                              
 - StabilizeBedrockRelative() — redistributes bedrock.                                                                                                                        
 - StabilizeBedrockAll() — performs terrain-wide bedrock stabilization.                                                                                                       
                                                                                                                                                                              
 The default slope thresholds correspond approximately to 33° for sand and 68° for bedrock.                                                                                   
                                                                                                                                                                              
 ### Initialization and export                                                                                                                                                
                                                                                                                                                                              
 Code/Source/desert.cpp                                                                                                                                                       
                                                                                                                                                                              
 This file handles the lifecycle of the terrain model:                                                                                                                        
                                                                                                                                                                              
 - DuneSediment::DuneSediment() — creates the terrain and populates it with randomized sediment and noise-based vegetation.                                                   
 - ExportObj() — exports a triangulated 3D mesh.                                                                                                                              
 - ExportJPG() — exports a grayscale heightmap.                                                                                                                               
                                                                                                                                                                              
 An interesting capability not exercised by main.cpp is OBJ export. You could generate a mesh by adding:                                                                      
                                                                                                                                                                              
 ```cpp                                                                                                                                                                       
   dune.ExportObj("transverse.obj");                                                                                                                                          
 ```                                                                                                                                                                          
                                                                                                                                                                              
 5. How to build and run                                                                                                                                                      
                                                                                                                                                                              
 ### Linux / GitHub Codespaces                                                                                                                                                
                                                                                                                                                                              
 The documented build procedure is:                                                                                                                                           
                                                                                                                                                                              
 ```bash                                                                                                                                                                      
   cd G++                                                                                                                                                                     
   make                                                                                                                                                                       
   ./Out/Desertscape                                                                                                                                                          
 ```                                                                                                                                                                          
                                                                                                                                                                              
 However, I tested the build in an isolated temporary directory and found that the default build fails with GCC 13.3 because desert.cpp uses uint8_t without explicitly       
 including <cstdint>.                                                                                                                                                         
                                                                                                                                                                              
 I verified that the following workaround compiles and links successfully without modifying the source:                                                                       
                                                                                                                                                                              
 ```bash                                                                                                                                                                      
   cd G++                                                                                                                                                                     
   make CXX='g++ -include cstdint'                                                                                                                                            
   ./Out/Desertscape                                                                                                                                                          
 ```                                                                                                                                                                          
                                                                                                                                                                              
 The JPEG files will be written to the process's current working directory.                                                                                                   
                                                                                                                                                                              
 ### Windows                                                                                                                                                                  
                                                                                                                                                                              
 Open one of the Visual Studio solutions, for example:                                                                                                                        
                                                                                                                                                                              
 VS2022/Desertscapes-CGF2019.sln                                                                                                                                              
                                                                                                                                                                              
 Then build and run using Ctrl + F5.                                                                                                                                          
                                                                                                                                                                              
 ### Other build observations                                                                                                                                                 
                                                                                                                                                                              
 - The Linux build targets C++14.                                                                                                                                             
 - Image writing is bundled through stb_image_write.h.                                                                                                                        
 - The simulation contains OpenMP parallelization directives.                                                                                                                 
 - The GNU Make configuration currently supplies -fopenmp at link time but not compilation time, so its OpenMP directives will not be enabled by the default GCC compilation  
   rules.                                                                                                                                                                     
 - There is no automated test suite. The checked-in images in Results/ serve as visual reference outputs.                                                                     
 - The README says three JPEG files are generated, but the actual implementation generates four.                                                                              
                                                                                                                                                                              
 I verified compilation with the workaround, but did not run the full simulation. No repository files were modified.                                                          
                                                                                                                                                                              
 6. Recommended reading path                                                                                                                                                  
                                                                                                                                                                              
 For a first pass, I would read the following files in this order:                                                                                                            
                                                                                                                                                                              
 ┌───────┬───────────────────────┬─────────────────────────────────────────────────────────┬────────────────┐                                                                 
 │ Order │ File                  │ What to focus on                                        │ Estimated time │                                                                 
 ├───────┼───────────────────────┼─────────────────────────────────────────────────────────┼────────────────┤                                                                 
 │ 1     │ README.md             │ Research motivation and scope                           │ 2 min          │                                                                 
 ├───────┼───────────────────────┼─────────────────────────────────────────────────────────┼────────────────┤                                                                 
 │ 2     │ main.cpp              │ How the four scenarios are configured and executed      │ 3 min          │                                                                 
 ├───────┼───────────────────────┼─────────────────────────────────────────────────────────┼────────────────┤                                                                 
 │ 3     │ desert.h              │ Simulation state, parameters, and public API            │ 5 min          │                                                                 
 ├───────┼───────────────────────┼─────────────────────────────────────────────────────────┼────────────────┤                                                                 
 │ 4     │ desert.cpp            │ Terrain initialization and representation               │ 5 min          │                                                                 
 ├───────┼───────────────────────┼─────────────────────────────────────────────────────────┼────────────────┤                                                                 
 │ 5     │ desert-simulation.cpp │ The central wind-driven transport algorithm             │ 15 min         │                                                                 
 ├───────┼───────────────────────┼─────────────────────────────────────────────────────────┼────────────────┤                                                                 
 │ 6     │ desert-flow.cpp       │ How unstable terrain is corrected                       │ 10 min         │                                                                 
 ├───────┼───────────────────────┼─────────────────────────────────────────────────────────┼────────────────┤                                                                 
 │ 7     │ basics.h              │ Grid storage, interpolation, gradients, and coordinates │ As needed      │                                                                 
 └───────┴───────────────────────┴─────────────────────────────────────────────────────────┴────────────────┘                                                                 
                                                                                                                                                                              
 Read vec.h and noise.h selectively when you encounter an unfamiliar mathematical operation. There is little reason to read stb_image_write.h unless you are changing the     
 image exporter.                                                                                                                                                              
                                                                                                                                                                              
 7. Where to make changes                                                                                                                                                     
                                                                                                                                                                              
 If your goal is to experiment with or extend the simulator, these are the most useful starting points:                                                                       
                                                                                                                                                                              
 ┌─────────────────────────────────────┬───────────────────────────────────────────┐                                                                                          
 │ Goal                                │ File to modify                            │                                                                                          
 ├─────────────────────────────────────┼───────────────────────────────────────────┤                                                                                          
 │ Add a new desert scenario           │ Code/Source/main.cpp                      │                                                                                          
 ├─────────────────────────────────────┼───────────────────────────────────────────┤                                                                                          
 │ Change wind strength or direction   │ Code/Source/main.cpp                      │                                                                                          
 ├─────────────────────────────────────┼───────────────────────────────────────────┤                                                                                          
 │ Change the initial sand supply      │ Code/Source/main.cpp                      │                                                                                          
 ├─────────────────────────────────────┼───────────────────────────────────────────┤                                                                                          
 │ Change terrain resolution           │ Code/Source/desert.cpp                    │                                                                                          
 ├─────────────────────────────────────┼───────────────────────────────────────────┤                                                                                          
 │ Adjust slope thresholds             │ Code/Include/desert.h                     │                                                                                          
 ├─────────────────────────────────────┼───────────────────────────────────────────┤                                                                                          
 │ Change sand transport behavior      │ Code/Source/desert-simulation.cpp         │                                                                                          
 ├─────────────────────────────────────┼───────────────────────────────────────────┤                                                                                          
 │ Implement more complex wind models  │ ComputeWindAtCell()                       │                                                                                          
 ├─────────────────────────────────────┼───────────────────────────────────────────┤                                                                                          
 │ Change vegetation distribution      │ Code/Source/desert.cpp                    │                                                                                          
 ├─────────────────────────────────────┼───────────────────────────────────────────┤                                                                                          
 │ Change erosion behavior             │ PerformAbrasionOnCell()                   │                                                                                          
 ├─────────────────────────────────────┼───────────────────────────────────────────┤                                                                                          
 │ Change avalanche behavior           │ Code/Source/desert-flow.cpp               │                                                                                          
 ├─────────────────────────────────────┼───────────────────────────────────────────┤                                                                                          
 │ Add a new export format             │ Code/Source/desert.cpp                    │                                                                                          
 ├─────────────────────────────────────┼───────────────────────────────────────────┤                                                                                          
 │ Fix Linux build and OpenMP settings │ G++/Desertscape.make and G++/premake4.lua │                                                                                          
 └─────────────────────────────────────┴───────────────────────────────────────────┘                                                                                          
                                                                                                                                                                              
 In short: this is a compact, approachable research simulator rather than a large application framework. Start with main.cpp, understand the three terrain layers in          
 desert.h, and then spend most of your time in SimulationStepWorldSpace(). Those three pieces explain the bulk of how the project works.
 ---

An interesting capability not exercised by main.cpp is OBJ export. You could generate a mesh by adding:                                                                      
                                                                                                                                                                              
 ```cpp                                                                                                                                                                       
   dune.ExportObj("transverse.obj");                                                                                                                                          
 ```                      