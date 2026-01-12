# Testcase — Linux Software Engineer (m/f/d) — Quantum-Systems
This repository contains my solutions and test notes for the coding tasks given as part of my application for the Linux Software Engineer (m/f/d) position at Quantum-Systems.

Contents of this submission
- `cpp_task.pdf` — The answer to Question 1 is documented in cpp_task.pdf, which explains the identified issues and the reasoning behind the fixes.
- `main.cpp` — the original/submitted file referenced in `cpp_task.pdf`, which represents the final, fixed version of the code.
- `python_task_fixed.py` — corrected and tested implementation for Question 2 (matrix rotation in-place).
- `UDPScheduler.cpp` — a compact Linux C++14 implementation for Question 3 (simple UDP scheduler).
- This `README.md` — usage, test cases, rationale and trade-offs.

Summary / high-level notes
- Question 1: The answer and rationale are in `cpp_task.pdf`. A corrected/cleaned version of the `main.cpp` is provided as proposed fixed solution.
- Question 2: I fixed a matrix rotation implementation to correctly rotate square matrices in-place. Key changes and reasoning are documented below and demonstrated in `Python_task_fixed.py`.
- Question 3: I provide a simple, Linux-targeted C++14 UDP scheduler in `UDPScheduler.cpp` with a minimal API and a clear set of trade-offs. This is intentionally straightforward and suitable for small numbers of tasks.

Question 1 — location of answer and fixed file
- Full explanation for Question 1 is in `cpp_task.pdf`.
- A proposed, cleaned and fixed source file is provided as `main.cpp`. This file:
  - Compiles cleanly on Linux (g++),
  - Fixes any logic/bug issues called out in the task.
  - Adds clear comments and minimal defensive checks.

Question 2 — matrix rotation (what I changed and why)
Problem summary
- The original implementation attempted an in-place rotation but used element-wise assignments which overwrote values needed later in the algorithm, producing incorrect results for many inputs.

What I changed
- Added an explicit guard that the matrix is square. In-place rotation (as implemented) assumes a square matrix; rotating non-square matrices requires a different algorithm or temporary structure, so the function now fails fast for non-square input.
- Replaced the broken element-wise overwriting approach with the common two-step in-place method:
  1. Transpose the matrix (swap element (i, j) with (j, i) for i < j).
  2. Reverse each row.
- The transpose + reverse approach preserves data correctness and does the rotation in-place without using O(n^2) extra memory.

Why this change
- The original overwrites values that are still needed; the two-step method avoids that by rearranging values in a way that doesn't destroy source data required later.
- The square-matrix guard prevents undefined or incorrect behavior and makes the contract explicit.

Question 3 — simple Linux-only UDP scheduler
Design summary
- A compact, minimal C++14 implementation that provides:
  - send_now(ip, port, message): blocking send returns success/failure.
  - send_after(ip, port, message, seconds): schedule a one-shot send after X seconds (1..255). Non-blocking; returns a task id (0 = error).
  - send_periodic(ip, port, message, seconds): schedule periodic send every X seconds (1..255). Non-blocking; returns a task id (0 = error).
  - cancel(task_id): cancel a scheduled task (returns true if the task was cancelled).
  - Clean shutdown in destructor: all tasks are cancelled and their threads are joined.

Implementation notes
- Uses a single UDP socket (IPv4) shared by sending threads.
- Spawns one std::thread per scheduled task (one-shot or periodic). Each task waits on a condition variable with a timed wait and is woken early by cancellation. Upon wake it either sends (if time arrived) or exits if cancelled.
- Cancellation wakes the task's condition variable so threads exit promptly.
- This is intentionally simple and readable; it is suitable when the expected number of scheduled tasks is small.

Trade-offs
- Simplicity: easy to read and maintain. One thread per task is straightforward but does not scale to thousands of tasks, for larger scale use a centralized scheduler (timer wheel, priority queue + single worker thread, or epoll-based approach).
- Platform: Linux-only (POSIX sockets and Linux headers used). IPv4-only for clarity can be extended to IPv6.
- Dependencies: only requires C++14 and pthread (std::thread uses pthread underneath).

Compilation
- Compile on Linux:
  g++ -std=c++14 -pthread UDPScheduler.cpp -o udp_sched


Thank you for reviewing my submission. I welcome feedback.