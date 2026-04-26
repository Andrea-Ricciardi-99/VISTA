# run_llama_server.sh
#!/bin/bash

if [ -z "$1" ]; then
  echo "Usage: $0 <llama_cpp_dir>"
  exit 1
fi

LLAMA_CPP_DIR="$1"

if [ ! -d "$LLAMA_CPP_DIR" ]; then
  echo "Error: Directory '$LLAMA_CPP_DIR' not found."
  exit 1
fi

echo "Starting llama-server from $LLAMA_CPP_DIR"
cd "$LLAMA_CPP_DIR" || exit

./llama-server \
  -m ~/models/gemma-4/gemma-4-E4B-it-Q4_K_M.gguf \
  --alias vista-gemma \
  --mmproj ~/models/gemma-4/mmproj-F16.gguf \
  --no-mmproj-offload \
  --host 0.0.0.0 \
  --port 8080 \
  -ngl 99 \
  -c 2048