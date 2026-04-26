# VISTA — Visual Intelligence State-Tree Architecture

## Project Summary
VISTA is a robotics middleware framework that bridges on-device Vision-Language Model (VLM) perception with reactive Behavior Tree (BT) control. It targets edge deployment (NVIDIA Jetson, embedded hardware) with no cloud dependency and no fine-tuning required.

## Architecture
Two decoupled loops:

**Slow loop — VLM perception (~2–5 Hz)**
- A ROS2 Python node runs Gemma 4 E4B (7.5B MoE, GGUF Q4_K_M) via a local llama.cpp HTTP server (OpenAI-compatible API at localhost:8080)
- Each tick sends a JPEG frame + system prompt → Gemma returns a structured JSON written to a shared Blackboard
- Blackboard schema: `{scene_state: string, hazard_level: int 0-3, target_visible: bool, target_bbox: [x1,y1,x2,y2]|null, confidence: float, description: string}`
- System prompt is loaded from a YAML config file — swapping YAML changes the robot domain without touching code

**Fast loop — Behavior Tree (~50 Hz)**
- BehaviorTree.CPP v4 reads the Blackboard and selects actions via a priority Fallback node
- Priority order: (1) `hazard_level >= 2` → `recovery_behavior()`, (2) `target_visible == true` → `pursue_target(bbox)`, (3) else → `default_behavior()`
- These three functions are user-implemented stubs — VISTA only provides the decision layer

## Key Design Principles
- VLM is architecturally isolated as a pure state estimator — writes to Blackboard only, never triggers actions directly
- Safety-critical logic is hardcoded in the BT and cannot be modified by the model
- Fully offline, no cloud APIs
- Domain-agnostic via YAML prompt configuration

## Stack
- OS: Ubuntu 24.04
- Middleware: ROS2 Jazzy
- BT engine: BehaviorTree.CPP v4
- Inference: llama.cpp (CUDA build b8849), server at localhost:8080
- Model: Gemma 4 E4B it Q4_K_M GGUF (Unsloth), mmproj-F16.gguf for vision
- Dev hardware: HP ZBook Firefly G11 — Intel Core Ultra 7 155H, 32GB RAM, NVIDIA RTX A500 (4GB VRAM)
- Target deployment: NVIDIA Jetson Orin Nano

## Current Status
- [x] llama.cpp built from source with CUDA
- [x] Gemma 4 E4B Q4_K_M + mmproj downloaded and running
- [x] Vision confirmed working via API and built-in web UI
- [x] Server config: `-ngl 99 --no-mmproj-offload -c 2048`
- [ ] ROS2 Gemma perception node
- [ ] Thread-safe Blackboard implementation
- [ ] BT scaffold
- [ ] YAML config loader
- [ ] End-to-end integration test

## How to Start the Inference Server
```bash
cd ~/Documents/GitHub/llama.cpp
./llama-server \
  -m ~/models/gemma-4/gemma-4-E4B-it-Q4_K_M.gguf \
  --mmproj ~/models/gemma-4/mmproj-F16.gguf \
  --no-mmproj-offload \
  --host 0.0.0.0 \
  --port 8080 \
  -ngl 99 \
  -c 2048
```
