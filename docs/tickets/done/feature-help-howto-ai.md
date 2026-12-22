# Help: a "how do I ..." search, perhaps by a local AI model

Created: 2026-11-28
Ideas: 87
Blocked-by: feature-help-app
Owner: -
Summary: Search in the help app answered by a small local model, with a one-click setup.

User 2026-11-28: "possibly powered by local ai (1 click setup but even 4GB
cpu can run a sane model, these days)". Later: after the help app.

## Log
- 2026-11-28 filed from the user's message of 2026-11-28 ("on help, we will work later")
- 2026-12-04 built.
  - "How do I ..." without AI: data/howto.txt holds about 30 entries (Q, K, A lines). Search (MOD+Space) answers "? question", and a query starting with "how" gets them mixed in. The scoring: question words count 2 in the entry's question and 1 in its keywords; only entries scoring at least half the best are shown. Enter shows the answer as a notice.
  - It went into search rather than the help app: the help app takes no text input yet, and search does.
  - The local model: the last result, "Ask the local AI", runs tools/panorama-ask in a terminal. With an Ollama-style server (PANORAMA_AI_URL, PANORAMA_AI_MODEL; default qwen2.5:1.5b) it asks the model, with the how-to as context. Without one it shows the closest entries and the one step that sets a model up (install Ollama, pull the model); that step is not run.
  - Defaults taken without the owner: nothing is installed; on plexus the GPU belongs to the local AI services, and a CPU model of about 1 GB is the suggestion.
  - tests/howto.sh.
- 2026-12-04 panorama-ask now speaks both Ollama's /api/generate and the OpenAI-style /v1/chat/completions (llama-server, a local AI broker).
  - Which server: PANORAMA_AI_URL first; else a local AI broker on this machine (its address read from its systemd unit, so no IP in the repo; its bearer key from /etc/llm/api-key, read from the file and never put on a command line); else Ollama, else llama-server, on loopback.
  - On plexus that is the local AI broker, using its default model.
  - Seen read-only: /health shows no model resident and the GPU reserved by an image service's render queue. So no chat request was sent: the first real question makes the broker load its model, as it decides, and panorama-ask says that first use may take minutes.
  - PANORAMA_AI_DRY=1 shows the request without sending it.
  - tests/howto.sh gained a fake OpenAI-style server on loopback that requires a key.
