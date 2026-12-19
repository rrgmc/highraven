#pragma once

#include "reporter/Transcript.h"

namespace highraven
{

// How Codex writes its transcripts, which it calls rollouts (docs/codex.md, "Tokens").
const TranscriptFormat &codexTranscript();

} // namespace highraven
