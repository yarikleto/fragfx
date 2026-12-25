// Carries out the clips of a job inside the game. Started by crates/fragfx-core/src/render.rs through two variables:
// AFX_JOB names the plan to read, AFX_JOB_STATUS the file that receives progress and results.
#pragma once

namespace jobs {
void OnTick(); // main thread, every main-loop pass; does nothing without a job
} // namespace jobs
