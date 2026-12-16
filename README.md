# CampusAssist — Integrated Campus Management System

**CampusAssist** is a single-file, menu-driven Campus Management System written in **C (C11)**. It integrates student records, library catalog and loan tracking, book reservation waiting lists, and facility maintenance complaints into one cohesive CLI application—backed by custom-built data structures, RFC-4180 CSV persistence, and a built-in comparative performance benchmark.

---

## Features & Modules

### 1. Student Management
- Register, update, remove, and look up students by ID.
- Prevents removing students who have unreturned library books (and automatically clears pending reservations upon removal).
- Generate sorted student directories by **Name**, **Department**, or **CGPA**.

### 2. Library Catalog & Borrowing
- Add, update, and remove books with real-time tracking of `total_copies`, `available_copies`, and `held_copies`.
- Search books by **Book ID** (exact), **Title Prefix**, or **Title Keyword** (case-insensitive substring).
- Issue and return books with automatic validation against duplicate loans and negative copy counts.

### 3. Book Reservations & Waiting Lists
- Per-book FIFO waiting list when `0` copies are available.
- **Auto-Offer Promotion:** When a copy is returned or new copies are added, the system automatically reserves a copy (`RES_OFFERED`) for the next eligible student in the queue and prunes invalid requests.
- Students can accept/decline ready offers or cancel waiting reservations at any time.

### 4. Maintenance Complaints
- Submit facility complaints across categories (Classrooms, Electrical Equipment, Water Supply, Laboratories, Library Services, or Custom) with 4 priority levels: **Critical**, **High**, **Medium**, and **Low**.
- Administrators process pending complaints in strict **Priority + FIFO** order and update statuses (`Pending` → `In Progress` → `Resolved`).

### 5. Reports & Data Persistence
- Automatically loads and saves state across sessions using 5 RFC-4180 compliant CSV files:
  - `campus_students.csv`
  - `campus_books.csv`
  - `campus_loans.csv`
  - `campus_reservations.csv`
  - `campus_complaints.csv`
- Includes a **System Summary Report**, sorted reports for all modules, and a one-click **Demo Sample Data** loader.

### 6. Comparative Performance Benchmark
- Built-in `clock()` benchmarking suite evaluating synthetic datasets of **N = 100, 1,000, and 10,000** records:
  - **Student Lookup:** Hash Table vs. Linear Scan
  - **Book Search:** Hash Table (ID) vs. AVL Tree (Title) vs. Linear Scan (Title)
  - **Sorting:** Merge Sort vs. Insertion Sort
  - **Priority Queue:** Max-Heap `N` pushes + `N` pops

---

## Data Structures & Algorithms

| Module | Data Structures & Algorithms | Time Complexity (Average) |
| :--- | :--- | :--- |
| **Student Management** | Dynamic Hash Table (FNV-1a 64-bit + Separate Chaining, rehash at load factor `> 0.75`) | `O(1)` lookup / insert / delete |
| **Student & Complaint Sorting** | Merge Sort | `O(N log N)` |
| **Library Catalog (ID)** | Dynamic Hash Table (FNV-1a + Separate Chaining) | `O(1)` lookup / insert / delete |
| **Library Catalog (Title)** | Self-Balancing AVL Tree indexed by `(title, book_id)` | `O(log N)` exact search, `O(log N + k)` prefix search |
| **Active Loans** | Singly Linked List (with tail pointer) | `O(1)` append, `O(L)` search/remove |
| **Book Reservations** | Doubly Linked List FIFO Queue (per book) | `O(1)` enqueue / dequeue / middle unlink |
| **Maintenance Complaints** | Binary Max-Heap Priority Queue (Priority + Sequence FIFO tie-breaker) | `O(log N)` push / pop, `O(1)` peek |

---

## Getting Started

### Prerequisites
- A C11-compatible compiler such as **GCC** (MinGW-w64 / MSYS2 on Windows, or standard `gcc` on Linux/macOS).

### Compilation
```bash
gcc -Wall -Wextra -std=c11 -O2 campus_assist.c -o campus_assist
