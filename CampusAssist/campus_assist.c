/*
 * ============================================================================
 *  CampusAssist - Integrated Campus Management System (Single-File C Edition)
 * ============================================================================
 *  Data Structures & Algorithms Implemented:
 *    1. Student Management     : Dynamic Hash Table (FNV-1a + Separate Chaining)
 *                                + Merge Sort (by Name, Department, or CGPA)
 *    2. Library Catalog & Loans: Dynamic Hash Table (Book ID O(1) lookup)
 *                                + Self-Balancing AVL Tree (Title prefix/sorted)
 *                                + Singly Linked List (Active Borrowings)
 *    3. Book Reservations      : Doubly Linked List FIFO Queue per book
 *                                (O(1) enqueue/dequeue & O(1) middle cancel)
 *    4. Maintenance Complaints : Binary Max-Heap Priority Queue
 *                                (Priority level + sequence FIFO tie-breaker)
 *    5. Reports & Persistence  : RFC-4180 CSV File I/O + Sorted Reports
 *    6. Performance Benchmark  : clock() timing study for N = 100, 1000, 10000
 *
 *  Compile:
 *    gcc -Wall -Wextra -std=c11 -O2 campus_assist.c -o campus_assist
 *  Run:
 *    ./campus_assist
 *    ./campus_assist --benchmark
 * ============================================================================
 */

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ============================================================================
 * 1. CONSTANTS, ENUMERATIONS & CORE DATA STRUCTURES
 * ============================================================================ */

#define MAX_ID_LEN       24
#define MAX_NAME_LEN     64
#define MAX_DEPT_LEN     48
#define MAX_EMAIL_LEN    64
#define MAX_TITLE_LEN    100
#define MAX_CAT_LEN      48
#define MAX_DESC_LEN     160
#define MAX_TIME_LEN     24
#define MAX_LINE_LEN     1024

#define INITIAL_BUCKETS  127
#define MAX_LOAD_FACTOR  0.75

#define FILE_STUDENTS    "campus_students.csv"
#define FILE_BOOKS       "campus_books.csv"
#define FILE_LOANS       "campus_loans.csv"
#define FILE_RESERVES    "campus_reservations.csv"
#define FILE_COMPLAINTS  "campus_complaints.csv"

typedef enum {
    RES_WAITING = 0,
    RES_OFFERED = 1
} ReservationStatus;

typedef enum {
    PRIO_LOW      = 1,
    PRIO_MEDIUM   = 2,
    PRIO_HIGH     = 3,
    PRIO_CRITICAL = 4
} ComplaintPriority;

typedef enum {
    COMP_PENDING     = 0,
    COMP_IN_PROGRESS = 1,
    COMP_RESOLVED    = 2
} ComplaintStatus;

typedef enum {
    SORT_BY_NAME = 1,
    SORT_BY_DEPT = 2,
    SORT_BY_CGPA = 3
} StudentSortField;

typedef enum {
    CSORT_BY_PRIORITY = 1,
    CSORT_BY_STATUS   = 2
} ComplaintSortField;

/* --- Module 1: Student --- */
typedef struct {
    char   student_id[MAX_ID_LEN];
    char   name[MAX_NAME_LEN];
    char   department[MAX_DEPT_LEN];
    double cgpa;
    int    year;
    char   email[MAX_EMAIL_LEN];
} Student;

typedef struct StudentHashNode {
    Student data;
    struct StudentHashNode *next;
} StudentHashNode;

typedef struct {
    StudentHashNode **buckets;
    size_t bucket_count;
    size_t count;
} StudentTable;

/* --- Module 3: Book Reservation (Doubly Linked List FIFO Queue) --- */
typedef struct ReservationNode {
    int               res_id;
    char              student_id[MAX_ID_LEN];
    char              book_id[MAX_ID_LEN];
    ReservationStatus status;
    long long         seq_num;
    char              created_at[MAX_TIME_LEN];
    struct ReservationNode *prev;
    struct ReservationNode *next;
} ReservationNode;

typedef struct {
    ReservationNode *head;
    ReservationNode *tail;
    int count;
} ReservationQueue;

/* --- Module 2: Library Catalog (Hash Table + AVL Tree + Loan Linked List) --- */
typedef struct {
    char book_id[MAX_ID_LEN];
    char title[MAX_TITLE_LEN];
    char author[MAX_NAME_LEN];
    char category[MAX_CAT_LEN];
    int  total_copies;
    int  available_copies;
    int  held_copies; /* Copies reserved under RES_OFFERED waiting pickup */
    ReservationQueue reservations;
} Book;

typedef struct BookHashNode {
    Book *book;
    struct BookHashNode *next;
} BookHashNode;

typedef struct {
    BookHashNode **buckets;
    size_t bucket_count;
    size_t count;
} BookTable;

typedef struct BookAVLNode {
    Book *book;
    int   height;
    struct BookAVLNode *left;
    struct BookAVLNode *right;
} BookAVLNode;

typedef struct LoanNode {
    int  loan_id;
    char student_id[MAX_ID_LEN];
    char book_id[MAX_ID_LEN];
    char issue_date[MAX_TIME_LEN];
    struct LoanNode *next;
} LoanNode;

/* --- Module 4: Complaints (Master Dynamic Array + Pending Max-Heap) --- */
typedef struct {
    int               complaint_id;
    char              student_id[MAX_ID_LEN];
    char              category[MAX_CAT_LEN];
    char              description[MAX_DESC_LEN];
    ComplaintPriority priority;
    ComplaintStatus   status;
    long long         seq_num; /* Strictly increasing for FIFO tie-break */
    char              submitted_at[MAX_TIME_LEN];
    int               heap_pos; /* Index in pending_heap, -1 if not in heap */
} Complaint;

typedef struct {
    Complaint **items;
    size_t size;
    size_t capacity;
} ComplaintList;

typedef struct {
    Complaint **items;
    size_t size;
    size_t capacity;
} ComplaintMaxHeap;

/* --- Integrated Campus System --- */
typedef struct {
    StudentTable     students;
    BookTable        books;
    BookAVLNode     *title_avl;
    LoanNode        *active_loans;
    LoanNode        *active_loans_tail;
    size_t           loan_count;
    ComplaintList    complaints;
    ComplaintMaxHeap pending_heap;
    int              next_loan_id;
    int              next_res_id;
    int              next_complaint_id;
    long long        next_seq_num;
} CampusSystem;

/* ============================================================================
 * 2. MEMORY, STRING, CSV & SAFE CONSOLE INPUT UTILITIES
 * ============================================================================ */

static void *xmalloc(size_t size) {
    void *ptr = malloc(size ? size : 1);
    if (!ptr) {
        fprintf(stderr, "Fatal: Out of memory allocating %zu bytes.\n", size);
        exit(EXIT_FAILURE);
    }
    return ptr;
}

static void *xcalloc(size_t count, size_t size) {
    void *ptr = calloc(count ? count : 1, size ? size : 1);
    if (!ptr) {
        fprintf(stderr, "Fatal: Out of memory allocating %zu items.\n", count);
        exit(EXIT_FAILURE);
    }
    return ptr;
}

static void *xrealloc(void *old_ptr, size_t size) {
    void *ptr = realloc(old_ptr, size ? size : 1);
    if (!ptr) {
        fprintf(stderr, "Fatal: Out of memory reallocating %zu bytes.\n", size);
        exit(EXIT_FAILURE);
    }
    return ptr;
}

static void safe_copy(char *dst, const char *src, size_t dst_size) {
    if (dst_size == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t i = 0;
    while (i + 1 < dst_size && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static int str_casecmp(const char *a, const char *b) {
    while (*a && *b) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb) return ca - cb;
        a++;
        b++;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

static int str_ncasecmp(const char *a, const char *b, size_t n) {
    size_t i = 0;
    while (i < n && a[i] && b[i]) {
        int ca = tolower((unsigned char)a[i]);
        int cb = tolower((unsigned char)b[i]);
        if (ca != cb) return ca - cb;
        i++;
    }
    if (i == n) return 0;
    return tolower((unsigned char)a[i]) - tolower((unsigned char)b[i]);
}

static int str_contains_ci(const char *haystack, const char *needle) {
    if (!needle || !*needle) return 1;
    size_t nlen = strlen(needle);
    for (const char *p = haystack; *p; p++) {
        if (str_ncasecmp(p, needle, nlen) == 0) return 1;
    }
    return 0;
}

static void trim_whitespace(char *s) {
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) {
        s[--len] = '\0';
    }
    size_t start = 0;
    while (s[start] && isspace((unsigned char)s[start])) {
        start++;
    }
    if (start > 0) {
        memmove(s, s + start, len - start + 1);
    }
}

static void current_timestamp(char *buf, size_t size) {
    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);
    if (tm_info) {
        strftime(buf, size, "%Y-%m-%d %H:%M", tm_info);
    } else {
        safe_copy(buf, "2026-01-01 00:00", size);
    }
}

/* FNV-1a 64-bit hash (case-insensitive for IDs) */
static uint64_t hash_id(const char *id) {
    uint64_t h = 14695981039346656037ULL;
    while (*id) {
        h ^= (uint64_t)(unsigned char)tolower((unsigned char)*id);
        h *= 1099511628211ULL;
        id++;
    }
    return h;
}

static size_t next_prime_bucket(size_t current) {
    static const size_t primes[] = {
        127, 257, 521, 1031, 2053, 4099, 8209, 16411, 32771, 65537, 131101
    };
    size_t n = sizeof(primes) / sizeof(primes[0]);
    for (size_t i = 0; i < n; i++) {
        if (primes[i] > current) return primes[i];
    }
    return current * 2 + 1;
}

/* Reads a trimmed line safely; returns 1 on success, 0 on EOF */
static int read_line(const char *prompt, char *buf, size_t size) {
    if (prompt) {
        printf("%s", prompt);
        fflush(stdout);
    }
    if (!fgets(buf, (int)size, stdin)) {
        buf[0] = '\0';
        return 0;
    }
    size_t len = strlen(buf);
    if (len > 0 && buf[len - 1] == '\n') {
        buf[--len] = '\0';
    } else {
        int ch;
        while ((ch = getchar()) != '\n' && ch != EOF) {
            /* discard remainder of overlong line */
        }
    }
    trim_whitespace(buf);
    return 1;
}

static int read_nonempty_line(const char *prompt, char *buf, size_t size) {
    while (1) {
        if (!read_line(prompt, buf, size)) return 0;
        if (buf[0] != '\0') return 1;
        printf("  [!] Input cannot be empty. Please try again.\n");
    }
}

static int read_int_range(const char *prompt, int min_v, int max_v, int *out) {
    char line[128];
    while (1) {
        if (!read_line(prompt, line, sizeof(line))) return 0;
        if (line[0] == '\0') {
            printf("  [!] Please enter an integer between %d and %d.\n", min_v, max_v);
            continue;
        }
        char *endptr = NULL;
        long val = strtol(line, &endptr, 10);
        while (endptr && *endptr && isspace((unsigned char)*endptr)) endptr++;
        if (endptr && *endptr == '\0' && val >= min_v && val <= max_v) {
            *out = (int)val;
            return 1;
        }
        printf("  [!] Invalid number. Enter an integer in [%d, %d].\n", min_v, max_v);
    }
}

static int read_double_range(const char *prompt, double min_v, double max_v, double *out) {
    char line[128];
    while (1) {
        if (!read_line(prompt, line, sizeof(line))) return 0;
        if (line[0] == '\0') {
            printf("  [!] Please enter a number between %.2f and %.2f.\n", min_v, max_v);
            continue;
        }
        char *endptr = NULL;
        double val = strtod(line, &endptr);
        while (endptr && *endptr && isspace((unsigned char)*endptr)) endptr++;
        if (endptr && *endptr == '\0' && val >= min_v && val <= max_v) {
            *out = val;
            return 1;
        }
        printf("  [!] Invalid value. Enter a number in [%.2f, %.2f].\n", min_v, max_v);
    }
}

static void press_enter(void) {
    char dummy[16];
    read_line("\nPress Enter to continue...", dummy, sizeof(dummy));
}

/* RFC-4180 CSV field writer and parser */
static void csv_write_field(FILE *fp, const char *field) {
    int needs_quotes = 0;
    for (const char *p = field; *p; p++) {
        if (*p == ',' || *p == '"' || *p == '\n' || *p == '\r') {
            needs_quotes = 1;
            break;
        }
    }
    if (!needs_quotes) {
        fputs(field, fp);
        return;
    }
    fputc('"', fp);
    for (const char *p = field; *p; p++) {
        if (*p == '"') fputc('"', fp);
        fputc(*p, fp);
    }
    fputc('"', fp);
}

static int csv_parse_line(const char *line, char fields[][MAX_DESC_LEN], int max_fields) {
    int count = 0;
    const char *p = line;
    while (*p && *p != '\r' && *p != '\n' && count < max_fields) {
        char *out = fields[count];
        int out_len = 0;
        if (*p == '"') {
            p++;
            while (*p) {
                if (*p == '"') {
                    if (p[1] == '"') {
                        if (out_len + 1 < MAX_DESC_LEN) out[out_len++] = '"';
                        p += 2;
                    } else {
                        p++;
                        break;
                    }
                } else {
                    if (out_len + 1 < MAX_DESC_LEN) out[out_len++] = *p;
                    p++;
                }
            }
            while (*p && *p != ',' && *p != '\r' && *p != '\n') p++;
        } else {
            while (*p && *p != ',' && *p != '\r' && *p != '\n') {
                if (out_len + 1 < MAX_DESC_LEN) out[out_len++] = *p;
                p++;
            }
        }
        out[out_len] = '\0';
        count++;
        if (*p == ',') {
            p++;
            if (*p == '\0' || *p == '\r' || *p == '\n') {
                if (count < max_fields) {
                    fields[count++][0] = '\0';
                }
                break;
            }
        } else {
            break;
        }
    }
    return count;
}

static const char *priority_to_str(ComplaintPriority p) {
    switch (p) {
        case PRIO_CRITICAL: return "Critical";
        case PRIO_HIGH:     return "High";
        case PRIO_MEDIUM:   return "Medium";
        case PRIO_LOW:      return "Low";
        default:            return "Unknown";
    }
}

static const char *comp_status_to_str(ComplaintStatus s) {
    switch (s) {
        case COMP_PENDING:     return "Pending";
        case COMP_IN_PROGRESS: return "In Progress";
        case COMP_RESOLVED:    return "Resolved";
        default:               return "Unknown";
    }
}

static const char *res_status_to_str(ReservationStatus s) {
    return (s == RES_OFFERED) ? "OFFERED (Ready for Pickup)" : "WAITING";
}

/* ============================================================================
 * 3. MODULE 1: STUDENT MANAGEMENT (HASH TABLE + MERGE SORT)
 * ============================================================================ */

static void student_table_init(StudentTable *t, size_t initial_buckets) {
    t->bucket_count = initial_buckets ? initial_buckets : INITIAL_BUCKETS;
    t->buckets = (StudentHashNode **)xcalloc(t->bucket_count, sizeof(StudentHashNode *));
    t->count = 0;
}

static void student_table_free(StudentTable *t) {
    for (size_t i = 0; i < t->bucket_count; i++) {
        StudentHashNode *cur = t->buckets[i];
        while (cur) {
            StudentHashNode *nxt = cur->next;
            free(cur);
            cur = nxt;
        }
    }
    free(t->buckets);
    t->buckets = NULL;
    t->bucket_count = 0;
    t->count = 0;
}

static void student_table_rehash(StudentTable *t, size_t new_buckets) {
    StudentHashNode **nb = (StudentHashNode **)xcalloc(new_buckets, sizeof(StudentHashNode *));
    for (size_t i = 0; i < t->bucket_count; i++) {
        StudentHashNode *cur = t->buckets[i];
        while (cur) {
            StudentHashNode *nxt = cur->next;
            size_t idx = (size_t)(hash_id(cur->data.student_id) % new_buckets);
            cur->next = nb[idx];
            nb[idx] = cur;
            cur = nxt;
        }
    }
    free(t->buckets);
    t->buckets = nb;
    t->bucket_count = new_buckets;
}

static Student *student_find(const StudentTable *t, const char *student_id) {
    if (!t->buckets || t->bucket_count == 0) return NULL;
    size_t idx = (size_t)(hash_id(student_id) % t->bucket_count);
    StudentHashNode *cur = t->buckets[idx];
    while (cur) {
        if (str_casecmp(cur->data.student_id, student_id) == 0) {
            return &cur->data;
        }
        cur = cur->next;
    }
    return NULL;
}

/* Returns 1 on success, 0 if duplicate student_id */
static int student_insert(StudentTable *t, const Student *s) {
    if (student_find(t, s->student_id) != NULL) return 0;
    if ((double)(t->count + 1) / (double)t->bucket_count > MAX_LOAD_FACTOR) {
        student_table_rehash(t, next_prime_bucket(t->bucket_count));
    }
    size_t idx = (size_t)(hash_id(s->student_id) % t->bucket_count);
    StudentHashNode *node = (StudentHashNode *)xmalloc(sizeof(StudentHashNode));
    node->data = *s;
    node->next = t->buckets[idx];
    t->buckets[idx] = node;
    t->count++;
    return 1;
}

static int student_delete_raw(StudentTable *t, const char *student_id) {
    size_t idx = (size_t)(hash_id(student_id) % t->bucket_count);
    StudentHashNode *cur = t->buckets[idx];
    StudentHashNode *prev = NULL;
    while (cur) {
        if (str_casecmp(cur->data.student_id, student_id) == 0) {
            if (prev) prev->next = cur->next;
            else t->buckets[idx] = cur->next;
            free(cur);
            t->count--;
            return 1;
        }
        prev = cur;
        cur = cur->next;
    }
    return 0;
}

static Student **student_collect_array(const StudentTable *t, size_t *out_n) {
    *out_n = t->count;
    if (t->count == 0) return NULL;
    Student **arr = (Student **)xmalloc(t->count * sizeof(Student *));
    size_t k = 0;
    for (size_t i = 0; i < t->bucket_count; i++) {
        StudentHashNode *cur = t->buckets[i];
        while (cur) {
            arr[k++] = &cur->data;
            cur = cur->next;
        }
    }
    return arr;
}

static int compare_students(const Student *a, const Student *b, StudentSortField field) {
    int cmp = 0;
    if (field == SORT_BY_NAME) {
        cmp = str_casecmp(a->name, b->name);
        if (cmp == 0) cmp = str_casecmp(a->student_id, b->student_id);
    } else if (field == SORT_BY_DEPT) {
        cmp = str_casecmp(a->department, b->department);
        if (cmp == 0) cmp = str_casecmp(a->name, b->name);
        if (cmp == 0) cmp = str_casecmp(a->student_id, b->student_id);
    } else { /* SORT_BY_CGPA descending */
        if (a->cgpa > b->cgpa) cmp = -1;
        else if (a->cgpa < b->cgpa) cmp = 1;
        else cmp = str_casecmp(a->name, b->name);
    }
    return cmp;
}

static void merge_students_range(Student **arr, Student **tmp, size_t left, size_t mid,
                                 size_t right, StudentSortField field) {
    size_t i = left, j = mid + 1, k = left;
    while (i <= mid && j <= right) {
        if (compare_students(arr[i], arr[j], field) <= 0) {
            tmp[k++] = arr[i++];
        } else {
            tmp[k++] = arr[j++];
        }
    }
    while (i <= mid) tmp[k++] = arr[i++];
    while (j <= right) tmp[k++] = arr[j++];
    for (size_t p = left; p <= right; p++) {
        arr[p] = tmp[p];
    }
}

static void merge_sort_students_rec(Student **arr, Student **tmp, size_t left, size_t right,
                                    StudentSortField field) {
    if (left >= right) return;
    size_t mid = left + (right - left) / 2;
    merge_sort_students_rec(arr, tmp, left, mid, field);
    merge_sort_students_rec(arr, tmp, mid + 1, right, field);
    merge_students_range(arr, tmp, left, mid, right, field);
}

static void merge_sort_students(Student **arr, size_t n, StudentSortField field) {
    if (n <= 1) return;
    Student **tmp = (Student **)xmalloc(n * sizeof(Student *));
    merge_sort_students_rec(arr, tmp, 0, n - 1, field);
    free(tmp);
}

/* ============================================================================
 * 4. MODULE 2 & 3: BOOK HASH TABLE, TITLE AVL TREE, LOANS & RESERVATION QUEUE
 * ============================================================================ */

static void res_queue_init(ReservationQueue *q) {
    q->head = NULL;
    q->tail = NULL;
    q->count = 0;
}

static void res_queue_free(ReservationQueue *q) {
    ReservationNode *cur = q->head;
    while (cur) {
        ReservationNode *nxt = cur->next;
        free(cur);
        cur = nxt;
    }
    q->head = NULL;
    q->tail = NULL;
    q->count = 0;
}

static void res_queue_enqueue(ReservationQueue *q, ReservationNode *node) {
    node->prev = q->tail;
    node->next = NULL;
    if (q->tail) q->tail->next = node;
    else q->head = node;
    q->tail = node;
    q->count++;
}

static void res_queue_unlink(ReservationQueue *q, ReservationNode *node) {
    if (node->prev) node->prev->next = node->next;
    else q->head = node->next;
    if (node->next) node->next->prev = node->prev;
    else q->tail = node->prev;
    node->prev = NULL;
    node->next = NULL;
    q->count--;
}

static ReservationNode *res_queue_find_by_student(const ReservationQueue *q, const char *student_id) {
    ReservationNode *cur = q->head;
    while (cur) {
        if (str_casecmp(cur->student_id, student_id) == 0) return cur;
        cur = cur->next;
    }
    return NULL;
}

static ReservationNode *res_queue_find_by_id(const ReservationQueue *q, int res_id) {
    ReservationNode *cur = q->head;
    while (cur) {
        if (cur->res_id == res_id) return cur;
        cur = cur->next;
    }
    return NULL;
}

/* --- Book Hash Table --- */
static void book_table_init(BookTable *t, size_t initial_buckets) {
    t->bucket_count = initial_buckets ? initial_buckets : INITIAL_BUCKETS;
    t->buckets = (BookHashNode **)xcalloc(t->bucket_count, sizeof(BookHashNode *));
    t->count = 0;
}

static void book_table_free(BookTable *t) {
    for (size_t i = 0; i < t->bucket_count; i++) {
        BookHashNode *cur = t->buckets[i];
        while (cur) {
            BookHashNode *nxt = cur->next;
            res_queue_free(&cur->book->reservations);
            free(cur->book);
            free(cur);
            cur = nxt;
        }
    }
    free(t->buckets);
    t->buckets = NULL;
    t->bucket_count = 0;
    t->count = 0;
}

static void book_table_rehash(BookTable *t, size_t new_buckets) {
    BookHashNode **nb = (BookHashNode **)xcalloc(new_buckets, sizeof(BookHashNode *));
    for (size_t i = 0; i < t->bucket_count; i++) {
        BookHashNode *cur = t->buckets[i];
        while (cur) {
            BookHashNode *nxt = cur->next;
            size_t idx = (size_t)(hash_id(cur->book->book_id) % new_buckets);
            cur->next = nb[idx];
            nb[idx] = cur;
            cur = nxt;
        }
    }
    free(t->buckets);
    t->buckets = nb;
    t->bucket_count = new_buckets;
}

static Book *book_find(const BookTable *t, const char *book_id) {
    if (!t->buckets || t->bucket_count == 0) return NULL;
    size_t idx = (size_t)(hash_id(book_id) % t->bucket_count);
    BookHashNode *cur = t->buckets[idx];
    while (cur) {
        if (str_casecmp(cur->book->book_id, book_id) == 0) return cur->book;
        cur = cur->next;
    }
    return NULL;
}

static int book_table_insert(BookTable *t, Book *b) {
    if (book_find(t, b->book_id) != NULL) return 0;
    if ((double)(t->count + 1) / (double)t->bucket_count > MAX_LOAD_FACTOR) {
        book_table_rehash(t, next_prime_bucket(t->bucket_count));
    }
    size_t idx = (size_t)(hash_id(b->book_id) % t->bucket_count);
    BookHashNode *node = (BookHashNode *)xmalloc(sizeof(BookHashNode));
    node->book = b;
    node->next = t->buckets[idx];
    t->buckets[idx] = node;
    t->count++;
    return 1;
}

static Book *book_table_unlink(BookTable *t, const char *book_id) {
    size_t idx = (size_t)(hash_id(book_id) % t->bucket_count);
    BookHashNode *cur = t->buckets[idx];
    BookHashNode *prev = NULL;
    while (cur) {
        if (str_casecmp(cur->book->book_id, book_id) == 0) {
            Book *b = cur->book;
            if (prev) prev->next = cur->next;
            else t->buckets[idx] = cur->next;
            free(cur);
            t->count--;
            return b;
        }
        prev = cur;
        cur = cur->next;
    }
    return NULL;
}

/* --- Self-Balancing AVL Tree indexed by (title, book_id) --- */
static int avl_height(const BookAVLNode *n) {
    return n ? n->height : 0;
}

static int max_int(int a, int b) {
    return (a > b) ? a : b;
}

static int book_title_key_cmp(const char *title_a, const char *id_a,
                              const char *title_b, const char *id_b) {
    int c = str_casecmp(title_a, title_b);
    if (c != 0) return c;
    return str_casecmp(id_a, id_b);
}

static BookAVLNode *avl_rotate_right(BookAVLNode *y) {
    BookAVLNode *x = y->left;
    BookAVLNode *T2 = x->right;
    x->right = y;
    y->left = T2;
    y->height = max_int(avl_height(y->left), avl_height(y->right)) + 1;
    x->height = max_int(avl_height(x->left), avl_height(x->right)) + 1;
    return x;
}

static BookAVLNode *avl_rotate_left(BookAVLNode *x) {
    BookAVLNode *y = x->right;
    BookAVLNode *T2 = y->left;
    y->left = x;
    x->right = T2;
    x->height = max_int(avl_height(x->left), avl_height(x->right)) + 1;
    y->height = max_int(avl_height(y->left), avl_height(y->right)) + 1;
    return y;
}

static int avl_balance_factor(const BookAVLNode *n) {
    return n ? avl_height(n->left) - avl_height(n->right) : 0;
}

static BookAVLNode *avl_rebalance(BookAVLNode *node) {
    node->height = max_int(avl_height(node->left), avl_height(node->right)) + 1;
    int bal = avl_balance_factor(node);
    if (bal > 1) {
        if (avl_balance_factor(node->left) < 0) {
            node->left = avl_rotate_left(node->left);
        }
        return avl_rotate_right(node);
    }
    if (bal < -1) {
        if (avl_balance_factor(node->right) > 0) {
            node->right = avl_rotate_right(node->right);
        }
        return avl_rotate_left(node);
    }
    return node;
}

static BookAVLNode *avl_insert_book(BookAVLNode *node, Book *book) {
    if (!node) {
        BookAVLNode *leaf = (BookAVLNode *)xmalloc(sizeof(BookAVLNode));
        leaf->book = book;
        leaf->height = 1;
        leaf->left = NULL;
        leaf->right = NULL;
        return leaf;
    }
    int cmp = book_title_key_cmp(book->title, book->book_id,
                                 node->book->title, node->book->book_id);
    if (cmp < 0) node->left = avl_insert_book(node->left, book);
    else if (cmp > 0) node->right = avl_insert_book(node->right, book);
    else return node;
    return avl_rebalance(node);
}

static BookAVLNode *avl_min_node(BookAVLNode *node) {
    BookAVLNode *cur = node;
    while (cur && cur->left) cur = cur->left;
    return cur;
}

static BookAVLNode *avl_remove_book(BookAVLNode *node, const char *title, const char *book_id) {
    if (!node) return NULL;
    int cmp = book_title_key_cmp(title, book_id, node->book->title, node->book->book_id);
    if (cmp < 0) {
        node->left = avl_remove_book(node->left, title, book_id);
    } else if (cmp > 0) {
        node->right = avl_remove_book(node->right, title, book_id);
    } else {
        if (!node->left || !node->right) {
            BookAVLNode *child = node->left ? node->left : node->right;
            free(node);
            return child;
        }
        BookAVLNode *succ = avl_min_node(node->right);
        node->book = succ->book;
        node->right = avl_remove_book(node->right, succ->book->title, succ->book->book_id);
    }
    return avl_rebalance(node);
}

static void avl_free(BookAVLNode *node) {
    if (!node) return;
    avl_free(node->left);
    avl_free(node->right);
    free(node);
}

/* Exact title search (returns first match in O(log n)) */
static Book *avl_search_exact_title(const BookAVLNode *node, const char *title) {
    while (node) {
        int c = str_casecmp(title, node->book->title);
        if (c == 0) return node->book;
        node = (c < 0) ? node->left : node->right;
    }
    return NULL;
}

/* Range-pruned AVL prefix search in O(log n + k) */
static void avl_search_prefix(const BookAVLNode *node, const char *prefix,
                              Book **results, size_t *out_count, size_t max_results) {
    if (!node || *out_count >= max_results) return;
    size_t plen = strlen(prefix);
    int cmp = str_ncasecmp(node->book->title, prefix, plen);
    if (cmp >= 0) {
        avl_search_prefix(node->left, prefix, results, out_count, max_results);
    }
    if (cmp == 0 && *out_count < max_results) {
        results[(*out_count)++] = node->book;
    }
    if (cmp <= 0) {
        avl_search_prefix(node->right, prefix, results, out_count, max_results);
    }
}

static void avl_inorder_collect(const BookAVLNode *node, Book **arr, size_t *idx) {
    if (!node) return;
    avl_inorder_collect(node->left, arr, idx);
    arr[(*idx)++] = node->book;
    avl_inorder_collect(node->right, arr, idx);
}

/* --- Active Borrowings Linked List --- */
static LoanNode *loan_find(const CampusSystem *sys, const char *student_id, const char *book_id) {
    LoanNode *cur = sys->active_loans;
    while (cur) {
        if (str_casecmp(cur->student_id, student_id) == 0 &&
            str_casecmp(cur->book_id, book_id) == 0) {
            return cur;
        }
        cur = cur->next;
    }
    return NULL;
}

static int loan_count_for_student(const CampusSystem *sys, const char *student_id) {
    int count = 0;
    for (LoanNode *cur = sys->active_loans; cur; cur = cur->next) {
        if (str_casecmp(cur->student_id, student_id) == 0) count++;
    }
    return count;
}

static int loan_count_for_book(const CampusSystem *sys, const char *book_id) {
    int count = 0;
    for (LoanNode *cur = sys->active_loans; cur; cur = cur->next) {
        if (str_casecmp(cur->book_id, book_id) == 0) count++;
    }
    return count;
}

static LoanNode *loan_add_record(CampusSystem *sys, int loan_id, const char *student_id,
                                 const char *book_id, const char *issue_date) {
    LoanNode *node = (LoanNode *)xmalloc(sizeof(LoanNode));
    node->loan_id = loan_id;
    safe_copy(node->student_id, student_id, MAX_ID_LEN);
    safe_copy(node->book_id, book_id, MAX_ID_LEN);
    safe_copy(node->issue_date, issue_date, MAX_TIME_LEN);
    node->next = NULL;
    if (sys->active_loans_tail) {
        sys->active_loans_tail->next = node;
    } else {
        sys->active_loans = node;
    }
    sys->active_loans_tail = node;
    sys->loan_count++;
    return node;
}

static int loan_remove(CampusSystem *sys, const char *student_id, const char *book_id) {
    LoanNode *cur = sys->active_loans;
    LoanNode *prev = NULL;
    while (cur) {
        if (str_casecmp(cur->student_id, student_id) == 0 &&
            str_casecmp(cur->book_id, book_id) == 0) {
            if (prev) prev->next = cur->next;
            else sys->active_loans = cur->next;
            if (cur == sys->active_loans_tail) {
                sys->active_loans_tail = prev;
            }
            free(cur);
            sys->loan_count--;
            return 1;
        }
        prev = cur;
        cur = cur->next;
    }
    return 0;
}

static void loan_free_all(CampusSystem *sys) {
    LoanNode *cur = sys->active_loans;
    while (cur) {
        LoanNode *nxt = cur->next;
        free(cur);
        cur = nxt;
    }
    sys->active_loans = NULL;
    sys->active_loans_tail = NULL;
    sys->loan_count = 0;
}

/* ============================================================================
 * 5. MODULE 4: MAINTENANCE COMPLAINTS (MAX-HEAP PRIORITY QUEUE + MERGE SORT)
 * ============================================================================ */

static int heap_higher_priority(const Complaint *a, const Complaint *b) {
    if (a->priority != b->priority) {
        return a->priority > b->priority;
    }
    return a->seq_num < b->seq_num; /* Smaller seq_num = submitted earlier (FIFO) */
}

static void comp_list_init(ComplaintList *list) {
    list->capacity = 32;
    list->size = 0;
    list->items = (Complaint **)xmalloc(list->capacity * sizeof(Complaint *));
}

static void comp_list_push(ComplaintList *list, Complaint *c) {
    if (list->size == list->capacity) {
        list->capacity *= 2;
        list->items = (Complaint **)xrealloc(list->items, list->capacity * sizeof(Complaint *));
    }
    list->items[list->size++] = c;
}

static Complaint *comp_list_find(const ComplaintList *list, int complaint_id) {
    for (size_t i = 0; i < list->size; i++) {
        if (list->items[i]->complaint_id == complaint_id) return list->items[i];
    }
    return NULL;
}

static void comp_list_free(ComplaintList *list) {
    for (size_t i = 0; i < list->size; i++) {
        free(list->items[i]);
    }
    free(list->items);
    list->items = NULL;
    list->size = 0;
    list->capacity = 0;
}

static void heap_init(ComplaintMaxHeap *h) {
    h->capacity = 32;
    h->size = 0;
    h->items = (Complaint **)xmalloc(h->capacity * sizeof(Complaint *));
}

static void heap_free(ComplaintMaxHeap *h) {
    free(h->items);
    h->items = NULL;
    h->size = 0;
    h->capacity = 0;
}

static void heap_swap(ComplaintMaxHeap *h, size_t i, size_t j) {
    Complaint *tmp = h->items[i];
    h->items[i] = h->items[j];
    h->items[j] = tmp;
    h->items[i]->heap_pos = (int)i;
    h->items[j]->heap_pos = (int)j;
}

static void heap_sift_up(ComplaintMaxHeap *h, size_t idx) {
    while (idx > 0) {
        size_t parent = (idx - 1) / 2;
        if (heap_higher_priority(h->items[idx], h->items[parent])) {
            heap_swap(h, idx, parent);
            idx = parent;
        } else {
            break;
        }
    }
}

static void heap_sift_down(ComplaintMaxHeap *h, size_t idx) {
    while (1) {
        size_t best = idx;
        size_t left = 2 * idx + 1;
        size_t right = 2 * idx + 2;
        if (left < h->size && heap_higher_priority(h->items[left], h->items[best])) {
            best = left;
        }
        if (right < h->size && heap_higher_priority(h->items[right], h->items[best])) {
            best = right;
        }
        if (best == idx) break;
        heap_swap(h, idx, best);
        idx = best;
    }
}

static void heap_push(ComplaintMaxHeap *h, Complaint *c) {
    if (c->heap_pos >= 0) return; /* Already in heap */
    if (h->size == h->capacity) {
        h->capacity *= 2;
        h->items = (Complaint **)xrealloc(h->items, h->capacity * sizeof(Complaint *));
    }
    size_t idx = h->size++;
    h->items[idx] = c;
    c->heap_pos = (int)idx;
    heap_sift_up(h, idx);
}

static Complaint *heap_peek(const ComplaintMaxHeap *h) {
    return (h->size > 0) ? h->items[0] : NULL;
}

static Complaint *heap_remove_at(ComplaintMaxHeap *h, size_t idx) {
    if (idx >= h->size) return NULL;
    Complaint *removed = h->items[idx];
    removed->heap_pos = -1;
    h->size--;
    if (idx < h->size) {
        h->items[idx] = h->items[h->size];
        h->items[idx]->heap_pos = (int)idx;
        heap_sift_up(h, idx);
        heap_sift_down(h, (size_t)h->items[idx]->heap_pos);
    }
    return removed;
}

static Complaint *heap_pop(ComplaintMaxHeap *h) {
    return heap_remove_at(h, 0);
}

static int compare_complaints(const Complaint *a, const Complaint *b, ComplaintSortField field) {
    if (field == CSORT_BY_STATUS && a->status != b->status) {
        return (int)a->status - (int)b->status;
    }
    if (a->priority != b->priority) {
        return (int)b->priority - (int)a->priority; /* Critical (4) before Low (1) */
    }
    if (a->seq_num < b->seq_num) return -1;
    if (a->seq_num > b->seq_num) return 1;
    return a->complaint_id - b->complaint_id;
}

static void merge_complaints_range(Complaint **arr, Complaint **tmp, size_t left, size_t mid,
                                   size_t right, ComplaintSortField field) {
    size_t i = left, j = mid + 1, k = left;
    while (i <= mid && j <= right) {
        if (compare_complaints(arr[i], arr[j], field) <= 0) {
            tmp[k++] = arr[i++];
        } else {
            tmp[k++] = arr[j++];
        }
    }
    while (i <= mid) tmp[k++] = arr[i++];
    while (j <= right) tmp[k++] = arr[j++];
    for (size_t p = left; p <= right; p++) {
        arr[p] = tmp[p];
    }
}

static void merge_sort_complaints_rec(Complaint **arr, Complaint **tmp, size_t left, size_t right,
                                      ComplaintSortField field) {
    if (left >= right) return;
    size_t mid = left + (right - left) / 2;
    merge_sort_complaints_rec(arr, tmp, left, mid, field);
    merge_sort_complaints_rec(arr, tmp, mid + 1, right, field);
    merge_complaints_range(arr, tmp, left, mid, right, field);
}

static void merge_sort_complaints(Complaint **arr, size_t n, ComplaintSortField field) {
    if (n <= 1) return;
    Complaint **tmp = (Complaint **)xmalloc(n * sizeof(Complaint *));
    merge_sort_complaints_rec(arr, tmp, 0, n - 1, field);
    free(tmp);
}

/* ============================================================================
 * 6. INTEGRATED CROSS-MODULE SYSTEM OPERATIONS
 * ============================================================================ */

static void system_init(CampusSystem *sys, size_t init_buckets) {
    student_table_init(&sys->students, init_buckets);
    book_table_init(&sys->books, init_buckets);
    sys->title_avl = NULL;
    sys->active_loans = NULL;
    sys->active_loans_tail = NULL;
    sys->loan_count = 0;
    comp_list_init(&sys->complaints);
    heap_init(&sys->pending_heap);
    sys->next_loan_id = 1;
    sys->next_res_id = 1;
    sys->next_complaint_id = 1;
    sys->next_seq_num = 1;
}

static void system_free(CampusSystem *sys) {
    loan_free_all(sys);
    avl_free(sys->title_avl);
    sys->title_avl = NULL;
    book_table_free(&sys->books);
    student_table_free(&sys->students);
    heap_free(&sys->pending_heap);
    comp_list_free(&sys->complaints);
}

static void system_reset(CampusSystem *sys) {
    system_free(sys);
    system_init(sys, INITIAL_BUCKETS);
}

/*
 * Automatically offers newly available copies to the next eligible students in
 * the book's FIFO reservation queue. Invalid requests (e.g. deleted student or
 * student already holding the book) are pruned from the queue automatically.
 */
static void system_promote_reservations(CampusSystem *sys, Book *book, int verbose) {
    while (book->available_copies > 0) {
        ReservationNode *cur = book->reservations.head;
        ReservationNode *next_waiting = NULL;
        while (cur) {
            if (cur->status == RES_WAITING) {
                next_waiting = cur;
                break;
            }
            cur = cur->next;
        }
        if (!next_waiting) break;

        Student *st = student_find(&sys->students, next_waiting->student_id);
        if (!st || loan_find(sys, next_waiting->student_id, book->book_id) != NULL) {
            if (verbose) {
                printf("  [Reservation Queue] Removed invalid request #%d (Student %s).\n",
                       next_waiting->res_id, next_waiting->student_id);
            }
            res_queue_unlink(&book->reservations, next_waiting);
            free(next_waiting);
            continue;
        }

        next_waiting->status = RES_OFFERED;
        book->available_copies--;
        book->held_copies++;
        if (verbose) {
            printf("  [Auto-Offer] Book '%s' (%s) offered to next waiting student: %s (%s) [Res #%d].\n",
                   book->title, book->book_id, st->name, st->student_id, next_waiting->res_id);
        }
    }
}

static int system_add_book(CampusSystem *sys, const char *book_id, const char *title,
                           const char *author, const char *category, int total_copies) {
    if (total_copies < 0 || book_find(&sys->books, book_id) != NULL) return 0;
    Book *b = (Book *)xmalloc(sizeof(Book));
    safe_copy(b->book_id, book_id, MAX_ID_LEN);
    safe_copy(b->title, title, MAX_TITLE_LEN);
    safe_copy(b->author, author, MAX_NAME_LEN);
    safe_copy(b->category, category, MAX_CAT_LEN);
    b->total_copies = total_copies;
    b->available_copies = total_copies;
    b->held_copies = 0;
    res_queue_init(&b->reservations);

    book_table_insert(&sys->books, b);
    sys->title_avl = avl_insert_book(sys->title_avl, b);
    return 1;
}

static int system_update_book(CampusSystem *sys, Book *book, const char *new_title,
                              const char *new_author, const char *new_cat, int new_total,
                              int verbose) {
    int issued = loan_count_for_book(sys, book->book_id);
    if (new_total < issued + book->held_copies) {
        return 0; /* Would cause negative available copies */
    }
    if (new_title && new_title[0] && str_casecmp(new_title, book->title) != 0) {
        sys->title_avl = avl_remove_book(sys->title_avl, book->title, book->book_id);
        safe_copy(book->title, new_title, MAX_TITLE_LEN);
        sys->title_avl = avl_insert_book(sys->title_avl, book);
    } else if (new_title && new_title[0]) {
        safe_copy(book->title, new_title, MAX_TITLE_LEN);
    }
    if (new_author && new_author[0]) safe_copy(book->author, new_author, MAX_NAME_LEN);
    if (new_cat && new_cat[0]) safe_copy(book->category, new_cat, MAX_CAT_LEN);
    book->total_copies = new_total;
    book->available_copies = new_total - issued - book->held_copies;
    system_promote_reservations(sys, book, verbose);
    return 1;
}

static int system_remove_book(CampusSystem *sys, const char *book_id) {
    Book *b = book_find(&sys->books, book_id);
    if (!b) return -1;
    if (loan_count_for_book(sys, book_id) > 0) return 0; /* Active loans exist */
    sys->title_avl = avl_remove_book(sys->title_avl, b->title, b->book_id);
    book_table_unlink(&sys->books, book_id);
    res_queue_free(&b->reservations);
    free(b);
    return 1;
}

static int system_remove_student(CampusSystem *sys, const char *student_id) {
    if (!student_find(&sys->students, student_id)) return -1;
    if (loan_count_for_student(sys, student_id) > 0) return 0; /* Unreturned books */

    /* Remove any waiting or offered reservations belonging to this student */
    for (size_t i = 0; i < sys->books.bucket_count; i++) {
        for (BookHashNode *bn = sys->books.buckets[i]; bn; bn = bn->next) {
            Book *b = bn->book;
            ReservationNode *rn = res_queue_find_by_student(&b->reservations, student_id);
            if (rn) {
                int was_offered = (rn->status == RES_OFFERED);
                res_queue_unlink(&b->reservations, rn);
                free(rn);
                if (was_offered && b->held_copies > 0) {
                    b->held_copies--;
                    b->available_copies++;
                    system_promote_reservations(sys, b, 1);
                }
            }
        }
    }
    student_delete_raw(&sys->students, student_id);
    return 1;
}

/*
 * Issue statuses:
 *   1 = Issued successfully
 *  -1 = Student not registered
 *  -2 = Book not found
 *  -3 = Student already has an active copy of this book
 *  -4 = No copies available (0 available; suggest reservation)
 */
static int system_issue_book(CampusSystem *sys, const char *student_id,
                             const char *book_id, int verbose) {
    Student *st = student_find(&sys->students, student_id);
    if (!st) return -1;
    Book *b = book_find(&sys->books, book_id);
    if (!b) return -2;
    if (loan_find(sys, st->student_id, b->book_id) != NULL) return -3;

    /* Fulfill RES_OFFERED directly if this student holds an active offer */
    ReservationNode *rn = res_queue_find_by_student(&b->reservations, st->student_id);
    if (rn && rn->status == RES_OFFERED) {
        res_queue_unlink(&b->reservations, rn);
        free(rn);
        if (b->held_copies > 0) b->held_copies--;
        char ts[MAX_TIME_LEN];
        current_timestamp(ts, sizeof(ts));
        loan_add_record(sys, sys->next_loan_id++, st->student_id, b->book_id, ts);
        if (verbose) {
            printf("  [OK] Fulfilled offered reservation and issued '%s' to %s.\n",
                   b->title, st->name);
        }
        return 1;
    }

    if (b->available_copies <= 0) return -4; /* Never allow negative copies */

    b->available_copies--;
    char ts[MAX_TIME_LEN];
    current_timestamp(ts, sizeof(ts));
    loan_add_record(sys, sys->next_loan_id++, st->student_id, b->book_id, ts);
    if (verbose) {
        printf("  [OK] Issued '%s' (%s) to %s (%s). Remaining copies: %d.\n",
               b->title, b->book_id, st->name, st->student_id, b->available_copies);
    }
    return 1;
}

/*
 * Return statuses:
 *   1 = Returned successfully (and checked waiting list)
 *  -1 = Book not found
 *  -2 = No active borrowing record for this student & book
 */
static int system_return_book(CampusSystem *sys, const char *student_id,
                              const char *book_id, int verbose) {
    Book *b = book_find(&sys->books, book_id);
    if (!b) return -1;
    if (!loan_remove(sys, student_id, b->book_id)) return -2;

    if (b->available_copies + b->held_copies < b->total_copies) {
        b->available_copies++;
    }
    if (verbose) {
        printf("  [OK] Book '%s' (%s) returned by %s.\n",
               b->title, b->book_id, student_id);
    }
    system_promote_reservations(sys, b, verbose);
    return 1;
}

/*
 * Reservation statuses:
 *  >0 = Created reservation ID
 *  -1 = Student not registered
 *  -2 = Book not found
 *  -3 = Student already borrowed this book
 *  -4 = Student already has an active reservation for this book
 *  -5 = Copies are currently available (borrow directly instead)
 */
static int system_place_reservation(CampusSystem *sys, const char *student_id,
                                    const char *book_id) {
    Student *st = student_find(&sys->students, student_id);
    if (!st) return -1;
    Book *b = book_find(&sys->books, book_id);
    if (!b) return -2;
    if (loan_find(sys, st->student_id, b->book_id) != NULL) return -3;
    if (res_queue_find_by_student(&b->reservations, st->student_id) != NULL) return -4;
    if (b->available_copies > 0) return -5;

    ReservationNode *rn = (ReservationNode *)xmalloc(sizeof(ReservationNode));
    rn->res_id = sys->next_res_id++;
    safe_copy(rn->student_id, st->student_id, MAX_ID_LEN);
    safe_copy(rn->book_id, b->book_id, MAX_ID_LEN);
    rn->status = RES_WAITING;
    rn->seq_num = sys->next_seq_num++;
    current_timestamp(rn->created_at, sizeof(rn->created_at));
    rn->prev = NULL;
    rn->next = NULL;

    res_queue_enqueue(&b->reservations, rn);
    return rn->res_id;
}

/* Cancel reservation by ID; if student_scope != NULL, enforces ownership */
static int system_cancel_reservation(CampusSystem *sys, const char *book_id, int res_id,
                                     const char *student_scope, int verbose) {
    Book *b = book_find(&sys->books, book_id);
    if (!b) return -1;
    ReservationNode *rn = res_queue_find_by_id(&b->reservations, res_id);
    if (!rn) return -2;
    if (student_scope && str_casecmp(rn->student_id, student_scope) != 0) return -3;

    int was_offered = (rn->status == RES_OFFERED);
    res_queue_unlink(&b->reservations, rn);
    free(rn);
    if (was_offered && b->held_copies > 0) {
        b->held_copies--;
        b->available_copies++;
        if (verbose) {
            printf("  [OK] Cancelled offered hold #%d; checking next eligible student...\n", res_id);
        }
        system_promote_reservations(sys, b, verbose);
    } else if (verbose) {
        printf("  [OK] Cancelled waiting reservation #%d.\n", res_id);
    }
    return 1;
}

static int system_submit_complaint(CampusSystem *sys, const char *student_id,
                                   const char *category, const char *description,
                                   ComplaintPriority prio) {
    Student *st = student_find(&sys->students, student_id);
    if (!st) return -1;

    Complaint *c = (Complaint *)xmalloc(sizeof(Complaint));
    c->complaint_id = sys->next_complaint_id++;
    safe_copy(c->student_id, st->student_id, MAX_ID_LEN);
    safe_copy(c->category, category, MAX_CAT_LEN);
    safe_copy(c->description, description, MAX_DESC_LEN);
    c->priority = prio;
    c->status = COMP_PENDING;
    c->seq_num = sys->next_seq_num++;
    current_timestamp(c->submitted_at, sizeof(c->submitted_at));
    c->heap_pos = -1;

    comp_list_push(&sys->complaints, c);
    heap_push(&sys->pending_heap, c);
    return c->complaint_id;
}

static int system_update_complaint_status(CampusSystem *sys, int complaint_id,
                                          ComplaintStatus new_status) {
    Complaint *c = comp_list_find(&sys->complaints, complaint_id);
    if (!c) return 0;

    ComplaintStatus old_status = c->status;
    c->status = new_status;
    if (old_status == COMP_PENDING && new_status != COMP_PENDING) {
        if (c->heap_pos >= 0) {
            heap_remove_at(&sys->pending_heap, (size_t)c->heap_pos);
        }
    } else if (old_status != COMP_PENDING && new_status == COMP_PENDING) {
        heap_push(&sys->pending_heap, c);
    }
    return 1;
}

/* ============================================================================
 * 7. MODULE 5: CSV PERSISTENCE (SAVE / LOAD) & REPORTS
 * ============================================================================ */

static int system_save_all(const CampusSystem *sys) {
    FILE *fp = NULL;

    /* 1. Save Students */
    fp = fopen(FILE_STUDENTS, "w");
    if (!fp) return 0;
    fprintf(fp, "student_id,name,department,cgpa,year,email\n");
    for (size_t i = 0; i < sys->students.bucket_count; i++) {
        for (StudentHashNode *n = sys->students.buckets[i]; n; n = n->next) {
            const Student *s = &n->data;
            csv_write_field(fp, s->student_id); fputc(',', fp);
            csv_write_field(fp, s->name);       fputc(',', fp);
            csv_write_field(fp, s->department); fputc(',', fp);
            fprintf(fp, "%.2f,%d,", s->cgpa, s->year);
            csv_write_field(fp, s->email);      fputc('\n', fp);
        }
    }
    fclose(fp);

    /* 2. Save Books */
    fp = fopen(FILE_BOOKS, "w");
    if (!fp) return 0;
    fprintf(fp, "book_id,title,author,category,total_copies,available_copies,held_copies\n");
    for (size_t i = 0; i < sys->books.bucket_count; i++) {
        for (BookHashNode *n = sys->books.buckets[i]; n; n = n->next) {
            const Book *b = n->book;
            csv_write_field(fp, b->book_id);  fputc(',', fp);
            csv_write_field(fp, b->title);    fputc(',', fp);
            csv_write_field(fp, b->author);   fputc(',', fp);
            csv_write_field(fp, b->category); fputc(',', fp);
            fprintf(fp, "%d,%d,%d\n", b->total_copies, b->available_copies, b->held_copies);
        }
    }
    fclose(fp);

    /* 3. Save Active Loans */
    fp = fopen(FILE_LOANS, "w");
    if (!fp) return 0;
    fprintf(fp, "loan_id,student_id,book_id,issue_date\n");
    for (LoanNode *ln = sys->active_loans; ln; ln = ln->next) {
        fprintf(fp, "%d,", ln->loan_id);
        csv_write_field(fp, ln->student_id); fputc(',', fp);
        csv_write_field(fp, ln->book_id);    fputc(',', fp);
        csv_write_field(fp, ln->issue_date); fputc('\n', fp);
    }
    fclose(fp);

    /* 4. Save Reservations (preserving FIFO order) */
    fp = fopen(FILE_RESERVES, "w");
    if (!fp) return 0;
    fprintf(fp, "res_id,student_id,book_id,status,seq_num,created_at\n");
    for (size_t i = 0; i < sys->books.bucket_count; i++) {
        for (BookHashNode *bn = sys->books.buckets[i]; bn; bn = bn->next) {
            for (ReservationNode *rn = bn->book->reservations.head; rn; rn = rn->next) {
                fprintf(fp, "%d,", rn->res_id);
                csv_write_field(fp, rn->student_id); fputc(',', fp);
                csv_write_field(fp, rn->book_id);    fputc(',', fp);
                fprintf(fp, "%d,%lld,", (int)rn->status, rn->seq_num);
                csv_write_field(fp, rn->created_at); fputc('\n', fp);
            }
        }
    }
    fclose(fp);

    /* 5. Save Complaints */
    fp = fopen(FILE_COMPLAINTS, "w");
    if (!fp) return 0;
    fprintf(fp, "complaint_id,student_id,category,description,priority,status,seq_num,submitted_at\n");
    for (size_t i = 0; i < sys->complaints.size; i++) {
        const Complaint *c = sys->complaints.items[i];
        fprintf(fp, "%d,", c->complaint_id);
        csv_write_field(fp, c->student_id);  fputc(',', fp);
        csv_write_field(fp, c->category);    fputc(',', fp);
        csv_write_field(fp, c->description); fputc(',', fp);
        fprintf(fp, "%d,%d,%lld,", (int)c->priority, (int)c->status, c->seq_num);
        csv_write_field(fp, c->submitted_at); fputc('\n', fp);
    }
    fclose(fp);
    return 1;
}

static int file_exists(const char *path) {
    FILE *fp = fopen(path, "r");
    if (!fp) return 0;
    fclose(fp);
    return 1;
}

static int system_load_all(CampusSystem *sys) {
    if (!file_exists(FILE_STUDENTS) && !file_exists(FILE_BOOKS)) {
        return 0; /* No saved files yet */
    }
    system_reset(sys);
    char line[MAX_LINE_LEN];
    char fields[10][MAX_DESC_LEN];

    /* 1. Load Students */
    FILE *fp = fopen(FILE_STUDENTS, "r");
    if (fp) {
        if (fgets(line, sizeof(line), fp)) { /* skip header */ }
        while (fgets(line, sizeof(line), fp)) {
            int n = csv_parse_line(line, fields, 6);
            if (n >= 6 && fields[0][0]) {
                Student s;
                safe_copy(s.student_id, fields[0], MAX_ID_LEN);
                safe_copy(s.name,       fields[1], MAX_NAME_LEN);
                safe_copy(s.department, fields[2], MAX_DEPT_LEN);
                s.cgpa = strtod(fields[3], NULL);
                s.year = (int)strtol(fields[4], NULL, 10);
                safe_copy(s.email,      fields[5], MAX_EMAIL_LEN);
                student_insert(&sys->students, &s);
            }
        }
        fclose(fp);
    }

    /* 2. Load Books */
    fp = fopen(FILE_BOOKS, "r");
    if (fp) {
        if (fgets(line, sizeof(line), fp)) { /* skip header */ }
        while (fgets(line, sizeof(line), fp)) {
            int n = csv_parse_line(line, fields, 7);
            if (n >= 7 && fields[0][0]) {
                int total = (int)strtol(fields[4], NULL, 10);
                if (total < 0) total = 0;
                system_add_book(sys, fields[0], fields[1], fields[2], fields[3], total);
            }
        }
        fclose(fp);
    }

    /* 3. Load Active Loans */
    fp = fopen(FILE_LOANS, "r");
    if (fp) {
        if (fgets(line, sizeof(line), fp)) { /* skip header */ }
        while (fgets(line, sizeof(line), fp)) {
            int n = csv_parse_line(line, fields, 4);
            if (n >= 4 && fields[1][0] && fields[2][0]) {
                int lid = (int)strtol(fields[0], NULL, 10);
                Book *b = book_find(&sys->books, fields[2]);
                if (b && student_find(&sys->students, fields[1])) {
                    loan_add_record(sys, lid, fields[1], b->book_id, fields[3]);
                    if (lid >= sys->next_loan_id) sys->next_loan_id = lid + 1;
                }
            }
        }
        fclose(fp);
    }

    /* 4. Load Reservations */
    fp = fopen(FILE_RESERVES, "r");
    if (fp) {
        if (fgets(line, sizeof(line), fp)) { /* skip header */ }
        while (fgets(line, sizeof(line), fp)) {
            int n = csv_parse_line(line, fields, 6);
            if (n >= 6 && fields[1][0] && fields[2][0]) {
                int rid = (int)strtol(fields[0], NULL, 10);
                ReservationStatus st = (ReservationStatus)strtol(fields[3], NULL, 10);
                long long seq = strtoll(fields[4], NULL, 10);
                Book *b = book_find(&sys->books, fields[2]);
                if (b && student_find(&sys->students, fields[1])) {
                    ReservationNode *rn = (ReservationNode *)xmalloc(sizeof(ReservationNode));
                    rn->res_id = rid;
                    safe_copy(rn->student_id, fields[1], MAX_ID_LEN);
                    safe_copy(rn->book_id, b->book_id, MAX_ID_LEN);
                    rn->status = (st == RES_OFFERED) ? RES_OFFERED : RES_WAITING;
                    rn->seq_num = seq;
                    safe_copy(rn->created_at, fields[5], MAX_TIME_LEN);
                    rn->prev = NULL;
                    rn->next = NULL;
                    res_queue_enqueue(&b->reservations, rn);
                    if (rn->status == RES_OFFERED) b->held_copies++;
                    if (rid >= sys->next_res_id) sys->next_res_id = rid + 1;
                    if (seq >= sys->next_seq_num) sys->next_seq_num = seq + 1;
                }
            }
        }
        fclose(fp);
    }

    /* Recompute consistent available_copies across all loaded books */
    for (size_t i = 0; i < sys->books.bucket_count; i++) {
        for (BookHashNode *bn = sys->books.buckets[i]; bn; bn = bn->next) {
            Book *b = bn->book;
            int issued = loan_count_for_book(sys, b->book_id);
            int avail = b->total_copies - issued - b->held_copies;
            b->available_copies = (avail >= 0) ? avail : 0;
        }
    }

    /* 5. Load Complaints */
    fp = fopen(FILE_COMPLAINTS, "r");
    if (fp) {
        if (fgets(line, sizeof(line), fp)) { /* skip header */ }
        while (fgets(line, sizeof(line), fp)) {
            int n = csv_parse_line(line, fields, 8);
            if (n >= 8 && fields[1][0]) {
                int cid = (int)strtol(fields[0], NULL, 10);
                int prio = (int)strtol(fields[4], NULL, 10);
                int st   = (int)strtol(fields[5], NULL, 10);
                long long seq = strtoll(fields[6], NULL, 10);
                Complaint *c = (Complaint *)xmalloc(sizeof(Complaint));
                c->complaint_id = cid;
                safe_copy(c->student_id, fields[1], MAX_ID_LEN);
                safe_copy(c->category, fields[2], MAX_CAT_LEN);
                safe_copy(c->description, fields[3], MAX_DESC_LEN);
                c->priority = (prio >= PRIO_LOW && prio <= PRIO_CRITICAL)
                              ? (ComplaintPriority)prio : PRIO_MEDIUM;
                c->status = (st >= COMP_PENDING && st <= COMP_RESOLVED)
                            ? (ComplaintStatus)st : COMP_PENDING;
                c->seq_num = seq;
                safe_copy(c->submitted_at, fields[7], MAX_TIME_LEN);
                c->heap_pos = -1;
                comp_list_push(&sys->complaints, c);
                if (c->status == COMP_PENDING) {
                    heap_push(&sys->pending_heap, c);
                }
                if (cid >= sys->next_complaint_id) sys->next_complaint_id = cid + 1;
                if (seq >= sys->next_seq_num) sys->next_seq_num = seq + 1;
            }
        }
        fclose(fp);
    }
    return 1;
}

static void system_seed_sample_data(CampusSystem *sys) {
    system_reset(sys);
    const Student samples[] = {
        {"S101", "Aarav Sharma",   "CSE", 9.15, 2, "aarav@campus.edu"},
        {"S102", "Priya Nair",     "ECE", 8.85, 3, "priya@campus.edu"},
        {"S103", "Rohan Verma",    "CSE", 7.90, 2, "rohan@campus.edu"},
        {"S104", "Meera Iyer",     "ME",  9.42, 4, "meera@campus.edu"},
        {"S105", "Kabir Khan",     "CE",  8.10, 1, "kabir@campus.edu"}
    };
    for (size_t i = 0; i < sizeof(samples) / sizeof(samples[0]); i++) {
        student_insert(&sys->students, &samples[i]);
    }

    system_add_book(sys, "B201", "Introduction to Algorithms", "Cormen et al.", "Algorithms", 2);
    system_add_book(sys, "B202", "Data Structures in C", "Reema Thareja", "Programming", 1);
    system_add_book(sys, "B203", "Operating System Concepts", "Silberschatz", "Systems", 2);
    system_add_book(sys, "B204", "Computer Networks", "Tanenbaum", "Networking", 3);

    /* Create realistic borrowing + waiting list + complaints */
    system_issue_book(sys, "S101", "B202", 0); /* B202 now has 0 copies left */
    system_place_reservation(sys, "S102", "B202");
    system_place_reservation(sys, "S103", "B202");
    system_issue_book(sys, "S104", "B201", 0);

    system_submit_complaint(sys, "S101", "Electrical Equipment",
                            "Lab 3 main circuit breaker tripping repeatedly", PRIO_CRITICAL);
    system_submit_complaint(sys, "S102", "Water Supply",
                            "2nd floor hostel water cooler not working", PRIO_HIGH);
    system_submit_complaint(sys, "S103", "Classrooms",
                            "Projector HDMI cable loose in Room 104", PRIO_MEDIUM);
    system_submit_complaint(sys, "S105", "Library Services",
                            "Reading hall AC fan making loud noise", PRIO_HIGH);
}

/* ============================================================================
 * 8. DISPLAY HELPERS & REPORTS
 * ============================================================================ */

static void print_student_header(void) {
    printf("%-10s %-22s %-8s %-6s %-4s %-22s\n",
           "ID", "Name", "Dept", "CGPA", "Year", "Email");
    printf("----------------------------------------------------------------------------\n");
}

static void print_student_row(const Student *s) {
    printf("%-10s %-22.22s %-8.8s %-6.2f %-4d %-22.22s\n",
           s->student_id, s->name, s->department, s->cgpa, s->year, s->email);
}

static void print_book_header(void) {
    printf("%-8s %-30s %-18s %-12s %5s %5s %5s %4s\n",
           "BookID", "Title", "Author", "Category", "Total", "Avail", "Held", "Wait");
    printf("---------------------------------------------------------------------------------------------\n");
}

static void print_book_row(const Book *b) {
    printf("%-8s %-30.30s %-18.18s %-12.12s %5d %5d %5d %4d\n",
           b->book_id, b->title, b->author, b->category,
           b->total_copies, b->available_copies, b->held_copies, b->reservations.count);
}

static void print_complaint_header(void) {
    printf("%-5s %-9s %-20s %-9s %-12s %-16s %-32s\n",
           "ID", "Student", "Category", "Priority", "Status", "Submitted", "Description");
    printf("--------------------------------------------------------------------------------------------------------------\n");
}

static void print_complaint_row(const Complaint *c) {
    printf("%-5d %-9s %-20.20s %-9s %-12s %-16s %-32.32s\n",
           c->complaint_id, c->student_id, c->category,
           priority_to_str(c->priority), comp_status_to_str(c->status),
           c->submitted_at, c->description);
}

static void display_students_sorted(const CampusSystem *sys, StudentSortField field) {
    size_t n = 0;
    Student **arr = student_collect_array(&sys->students, &n);
    if (n == 0) {
        printf("\n  No students registered.\n");
        return;
    }
    merge_sort_students(arr, n, field);
    printf("\n");
    print_student_header();
    for (size_t i = 0; i < n; i++) print_student_row(arr[i]);
    free(arr);
}

static void display_books_sorted_by_title(const CampusSystem *sys) {
    if (sys->books.count == 0) {
        printf("\n  Library catalog is empty.\n");
        return;
    }
    Book **arr = (Book **)xmalloc(sys->books.count * sizeof(Book *));
    size_t idx = 0;
    avl_inorder_collect(sys->title_avl, arr, &idx);
    printf("\n");
    print_book_header();
    for (size_t i = 0; i < idx; i++) print_book_row(arr[i]);
    free(arr);
}

static void display_book_waiting_list(const CampusSystem *sys, const Book *b) {
    printf("\nWaiting List for [%s] '%s' (Total=%d, Avail=%d, Held=%d):\n",
           b->book_id, b->title, b->total_copies, b->available_copies, b->held_copies);
    if (b->reservations.count == 0) {
        printf("  (Waiting list is empty.)\n");
        return;
    }
    printf("  %-6s %-10s %-20s %-26s %-16s\n",
           "ResID", "StudentID", "Name", "Status", "Requested At");
    printf("  --------------------------------------------------------------------------------\n");
    for (ReservationNode *rn = b->reservations.head; rn; rn = rn->next) {
        Student *st = student_find(&sys->students, rn->student_id);
        const char *sname = st ? st->name : "[UNREGISTERED / INVALID]";
        printf("  %-6d %-10s %-20.20s %-26s %-16s\n",
               rn->res_id, rn->student_id, sname, res_status_to_str(rn->status), rn->created_at);
    }
}

static void display_complaints_sorted(const CampusSystem *sys, ComplaintSortField field,
                                      int only_pending) {
    if (sys->complaints.size == 0) {
        printf("\n  No complaints recorded.\n");
        return;
    }
    Complaint **arr = (Complaint **)xmalloc(sys->complaints.size * sizeof(Complaint *));
    size_t n = 0;
    for (size_t i = 0; i < sys->complaints.size; i++) {
        if (!only_pending || sys->complaints.items[i]->status == COMP_PENDING) {
            arr[n++] = sys->complaints.items[i];
        }
    }
    if (n == 0) {
        printf("\n  No matching complaints found.\n");
        free(arr);
        return;
    }
    merge_sort_complaints(arr, n, field);
    printf("\n");
    print_complaint_header();
    for (size_t i = 0; i < n; i++) print_complaint_row(arr[i]);
    free(arr);
}

static void display_system_summary(const CampusSystem *sys) {
    int total_copies = 0, avail_copies = 0, held_copies = 0, total_wait = 0;
    for (size_t i = 0; i < sys->books.bucket_count; i++) {
        for (BookHashNode *bn = sys->books.buckets[i]; bn; bn = bn->next) {
            total_copies += bn->book->total_copies;
            avail_copies += bn->book->available_copies;
            held_copies  += bn->book->held_copies;
            total_wait   += bn->book->reservations.count;
        }
    }
    int c_pend = 0, c_prog = 0, c_res = 0, c_crit = 0;
    for (size_t i = 0; i < sys->complaints.size; i++) {
        const Complaint *c = sys->complaints.items[i];
        if (c->status == COMP_PENDING) {
            c_pend++;
            if (c->priority == PRIO_CRITICAL) c_crit++;
        } else if (c->status == COMP_IN_PROGRESS) {
            c_prog++;
        } else {
            c_res++;
        }
    }

    printf("\n================ CAMPUSASSIST SUMMARY REPORT ================\n");
    printf("  Registered Students         : %zu\n", sys->students.count);
    printf("  Library Unique Titles       : %zu\n", sys->books.count);
    printf("  Book Copies (Total/Avail)   : %d / %d\n", total_copies, avail_copies);
    printf("  Active Issued Copies        : %zu\n", sys->loan_count);
    printf("  Copies Held (Offered Res.)  : %d\n", held_copies);
    printf("  Total Waiting List Requests : %d\n", total_wait);
    printf("  Complaints (Total)          : %zu\n", sys->complaints.size);
    printf("    - Pending (Critical)      : %d (%d critical)\n", c_pend, c_crit);
    printf("    - In Progress             : %d\n", c_prog);
    printf("    - Resolved                : %d\n", c_res);
    printf("=============================================================\n");
}

/* ============================================================================
 * 9. MODULE 6: COMPARATIVE PERFORMANCE BENCHMARK (clock())
 * ============================================================================ */

static void insertion_sort_students(Student **arr, size_t n, StudentSortField field) {
    for (size_t i = 1; i < n; i++) {
        Student *key = arr[i];
        size_t j = i;
        while (j > 0 && compare_students(arr[j - 1], key, field) > 0) {
            arr[j] = arr[j - 1];
            j--;
        }
        arr[j] = key;
    }
}

static void run_performance_benchmark(void) {
    const size_t sizes[] = {100, 1000, 10000};
    const int LOOKUP_QUERIES = 100000;

    printf("\n================ COMPARATIVE PERFORMANCE BENCHMARK (clock()) ================\n");
    printf("Measuring isolated synthetic datasets for N = 100, 1,000, and 10,000 records.\n");
    printf("Lookups scaled to Q = %d queries (ms); Sorts = ms/sort; Heap = ms/(N push+pop).\n\n",
           LOOKUP_QUERIES);

    printf("%-7s | %-13s %-13s | %-13s %-13s %-13s | %-12s %-12s | %-11s\n",
           "N", "StuHash(ms)", "StuLin(ms)",
           "BkHashID(ms)", "BkAVL(ms)", "BkLinTit(ms)",
           "MergeSort", "InsSort(ms)", "HeapPushPop");
    printf("-----------------------------------------------------------------------------------------------------------------------\n");

    for (size_t s_idx = 0; s_idx < sizeof(sizes) / sizeof(sizes[0]); s_idx++) {
        size_t N = sizes[s_idx];
        CampusSystem bench;
        system_init(&bench, INITIAL_BUCKETS);

        /* Prepare deterministic pseudo-random permutation so AVL receives non-sorted titles */
        size_t *perm = (size_t *)xmalloc(N * sizeof(size_t));
        for (size_t i = 0; i < N; i++) perm[i] = i;
        srand(42U);
        for (size_t i = N - 1; i > 0; i--) {
            size_t j = (size_t)rand() % (i + 1);
            size_t tmp = perm[i];
            perm[i] = perm[j];
            perm[j] = tmp;
        }

        char (*stu_ids)[MAX_ID_LEN] = (char (*)[MAX_ID_LEN])xmalloc(N * MAX_ID_LEN);
        char (*bk_ids)[MAX_ID_LEN]  = (char (*)[MAX_ID_LEN])xmalloc(N * MAX_ID_LEN);
        char (*bk_tits)[MAX_TITLE_LEN] = (char (*)[MAX_TITLE_LEN])xmalloc(N * MAX_TITLE_LEN);

        for (size_t i = 0; i < N; i++) {
            size_t k = perm[i];
            Student st;
            snprintf(st.student_id, MAX_ID_LEN, "S%06zu", k);
            snprintf(st.name, MAX_NAME_LEN, "Student_%06zu", k);
            snprintf(st.department, MAX_DEPT_LEN, "DEPT%zu", k % 6);
            st.cgpa = 5.0 + (double)(k % 501) / 100.0;
            st.year = (int)(k % 4) + 1;
            snprintf(st.email, MAX_EMAIL_LEN, "s%06zu@campus.edu", k);
            student_insert(&bench.students, &st);
            safe_copy(stu_ids[i], st.student_id, MAX_ID_LEN);

            snprintf(bk_ids[i], MAX_ID_LEN, "B%06zu", k);
            snprintf(bk_tits[i], MAX_TITLE_LEN, "Book_Title_%06zu", k);
            system_add_book(&bench, bk_ids[i], bk_tits[i], "Author", "CS", 3);
        }

        size_t arr_n = 0;
        Student **stu_arr = student_collect_array(&bench.students, &arr_n);
        Book **bk_arr = (Book **)xmalloc(N * sizeof(Book *));
        size_t bk_idx = 0;
        avl_inorder_collect(bench.title_avl, bk_arr, &bk_idx);

        /* 1. Student Lookup: Hash Table vs Linear Array */
        volatile size_t sink = 0;
        clock_t t0 = clock();
        for (int q = 0; q < LOOKUP_QUERIES; q++) {
            Student *found = student_find(&bench.students, stu_ids[q % N]);
            if (found) sink++;
        }
        double stu_hash_ms = 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC;

        int lin_q = (N == 100) ? 10000 : ((N == 1000) ? 2000 : 400);
        t0 = clock();
        for (int q = 0; q < lin_q; q++) {
            const char *target = stu_ids[q % N];
            for (size_t j = 0; j < arr_n; j++) {
                if (str_casecmp(stu_arr[j]->student_id, target) == 0) {
                    sink++;
                    break;
                }
            }
        }
        double stu_lin_ms = (1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC) *
                            ((double)LOOKUP_QUERIES / (double)lin_q);

        /* 2. Book Search: Hash Table (ID) vs AVL Tree (Title) vs Linear Scan (Title) */
        t0 = clock();
        for (int q = 0; q < LOOKUP_QUERIES; q++) {
            Book *b = book_find(&bench.books, bk_ids[q % N]);
            if (b) sink++;
        }
        double bk_hash_ms = 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC;

        t0 = clock();
        for (int q = 0; q < LOOKUP_QUERIES; q++) {
            Book *b = avl_search_exact_title(bench.title_avl, bk_tits[q % N]);
            if (b) sink++;
        }
        double bk_avl_ms = 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC;

        t0 = clock();
        for (int q = 0; q < lin_q; q++) {
            const char *target = bk_tits[q % N];
            for (size_t j = 0; j < bk_idx; j++) {
                if (str_casecmp(bk_arr[j]->title, target) == 0) {
                    sink++;
                    break;
                }
            }
        }
        double bk_lin_ms = (1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC) *
                           ((double)LOOKUP_QUERIES / (double)lin_q);

        /* 3. Sorting: Merge Sort vs Insertion Sort */
        int merge_reps = (N == 100) ? 2000 : ((N == 1000) ? 200 : 20);
        Student **work = (Student **)xmalloc(N * sizeof(Student *));
        t0 = clock();
        for (int r = 0; r < merge_reps; r++) {
            memcpy(work, stu_arr, N * sizeof(Student *));
            merge_sort_students(work, N, SORT_BY_CGPA);
        }
        double merge_ms = (1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC) / merge_reps;

        int ins_reps = (N == 100) ? 2000 : ((N == 1000) ? 50 : 3);
        t0 = clock();
        for (int r = 0; r < ins_reps; r++) {
            memcpy(work, stu_arr, N * sizeof(Student *));
            insertion_sort_students(work, N, SORT_BY_CGPA);
        }
        double ins_ms = (1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC) / ins_reps;
        free(work);

        /* 4. Complaint Max-Heap: N pushes + N pops repeated for accurate clock() resolution */
        for (size_t i = 0; i < N; i++) {
            Complaint *c = (Complaint *)xmalloc(sizeof(Complaint));
            c->complaint_id = (int)i + 1;
            safe_copy(c->student_id, stu_ids[i], MAX_ID_LEN);
            safe_copy(c->category, "General", MAX_CAT_LEN);
            safe_copy(c->description, "Bench", MAX_DESC_LEN);
            c->priority = (ComplaintPriority)((i % 4) + 1);
            c->status = COMP_PENDING;
            c->seq_num = (long long)i + 1;
            safe_copy(c->submitted_at, "2026-01-01 00:00", MAX_TIME_LEN);
            c->heap_pos = -1;
            comp_list_push(&bench.complaints, c);
        }
        int heap_reps = (N == 100) ? 1000 : ((N == 1000) ? 100 : 10);
        t0 = clock();
        for (int r = 0; r < heap_reps; r++) {
            for (size_t i = 0; i < N; i++) {
                heap_push(&bench.pending_heap, bench.complaints.items[i]);
            }
            while (bench.pending_heap.size > 0) {
                heap_pop(&bench.pending_heap);
            }
        }
        double heap_ms = (1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC) / heap_reps;
        (void)sink;

        printf("%-7zu | %-13.3f %-13.3f | %-13.3f %-13.3f %-13.3f | %-12.4f %-12.4f | %-11.4f\n",
               N, stu_hash_ms, stu_lin_ms, bk_hash_ms, bk_avl_ms, bk_lin_ms,
               merge_ms, ins_ms, heap_ms);

        free(bk_arr);
        free(stu_arr);
        free(bk_tits);
        free(bk_ids);
        free(stu_ids);
        free(perm);
        system_free(&bench);
    }

    printf("\nObservations:\n");
    printf("  1. Student & Book Hash Tables stay near-constant O(1) as N grows 100x (100 -> 10,000)\n");
    printf("     thanks to dynamic rehashing (load factor <= 0.75), while Linear Scan grows O(N).\n");
    printf("  2. Book Title AVL Tree scales logarithmically O(log N), far outperforming Linear Scan.\n");
    printf("  3. Merge Sort scales smoothly as O(N log N) while Insertion Sort degrades as O(N^2).\n");
    printf("  4. Max-Heap Priority Queue processes N inserts and N extracts in O(N log N).\n");
    printf("=======================================================================================\n");
}

/* ============================================================================
 * 10. INTERACTIVE MENUS: LIBRARY SEARCH, STUDENT PORTAL & ADMIN PORTAL
 * ============================================================================ */

static void ui_search_book(const CampusSystem *sys) {
    printf("\n--- Search Library Catalog ---\n");
    printf("1. Search by Book ID (Hash Table O(1))\n");
    printf("2. Search by Title Prefix (AVL Tree O(log n))\n");
    printf("3. Search by Title Keyword (Substring)\n");
    int ch = 0;
    if (!read_int_range("Choice: ", 1, 3, &ch)) return;

    if (ch == 1) {
        char bid[MAX_ID_LEN];
        if (!read_nonempty_line("Enter Book ID: ", bid, sizeof(bid))) return;
        Book *b = book_find(&sys->books, bid);
        if (!b) {
            printf("  [!] Book '%s' not found.\n", bid);
            return;
        }
        print_book_header();
        print_book_row(b);
        printf("  Status: %d total, %d available, %d held for offers, %d waiting.\n",
               b->total_copies, b->available_copies, b->held_copies, b->reservations.count);
    } else if (ch == 2) {
        char prefix[MAX_TITLE_LEN];
        if (!read_nonempty_line("Enter Title Prefix: ", prefix, sizeof(prefix))) return;
        Book *matches[64];
        size_t count = 0;
        avl_search_prefix(sys->title_avl, prefix, matches, &count, 64);
        if (count == 0) {
            printf("  [!] No books starting with '%s'.\n", prefix);
            return;
        }
        print_book_header();
        for (size_t i = 0; i < count; i++) print_book_row(matches[i]);
    } else {
        char kw[MAX_TITLE_LEN];
        if (!read_nonempty_line("Enter Title Keyword: ", kw, sizeof(kw))) return;
        size_t found = 0;
        for (size_t i = 0; i < sys->books.bucket_count; i++) {
            for (BookHashNode *bn = sys->books.buckets[i]; bn; bn = bn->next) {
                if (str_contains_ci(bn->book->title, kw)) {
                    if (found == 0) print_book_header();
                    print_book_row(bn->book);
                    found++;
                }
            }
        }
        if (found == 0) printf("  [!] No books matching '%s'.\n", kw);
    }
}

static int ui_pick_complaint_category(char *cat_out, size_t size) {
    safe_copy(cat_out, "Other", size);
    printf("  Facility Category:\n");
    printf("    1. Classrooms\n    2. Electrical Equipment\n    3. Water Supply\n");
    printf("    4. Laboratories\n    5. Library Services\n    6. Other\n");
    int c = 6;
    if (!read_int_range("  Select category (1-6): ", 1, 6, &c)) return 0;
    switch (c) {
        case 1: safe_copy(cat_out, "Classrooms", size); break;
        case 2: safe_copy(cat_out, "Electrical Equipment", size); break;
        case 3: safe_copy(cat_out, "Water Supply", size); break;
        case 4: safe_copy(cat_out, "Laboratories", size); break;
        case 5: safe_copy(cat_out, "Library Services", size); break;
        default:
            return read_nonempty_line("  Enter custom category: ", cat_out, size);
    }
    return 1;
}

/* --- Student Portal --- */
static void student_portal(CampusSystem *sys) {
    char sid[MAX_ID_LEN];
    if (!read_nonempty_line("\nEnter your registered Student ID: ", sid, sizeof(sid))) return;
    Student *me = student_find(&sys->students, sid);
    if (!me) {
        printf("  [!] Access Denied: Student ID '%s' is not registered.\n", sid);
        printf("      Ask the Administrator to register you (or load sample data).\n");
        return;
    }

    while (1) {
        printf("\n=== STUDENT PORTAL (%s | %s) ===\n", me->name, me->student_id);
        printf("1. View My Profile, Loans & Book Offers\n");
        printf("2. Search Library Catalog\n");
        printf("3. View All Books (Sorted by Title)\n");
        printf("4. Borrow / Request a Book\n");
        printf("5. Return a Borrowed Book\n");
        printf("6. Accept / Decline Pending Book Offer\n");
        printf("7. Cancel My Book Reservation\n");
        printf("8. Submit Maintenance Complaint\n");
        printf("9. Check My Complaint Statuses\n");
        printf("0. Back to Role Menu\n");

        int ch = 0;
        if (!read_int_range("Select option: ", 0, 9, &ch)) return;
        if (ch == 0) break;

        switch (ch) {
            case 1: {
                printf("\n--- My Profile ---\n");
                print_student_header();
                print_student_row(me);
                printf("\n--- My Active Borrowed Books ---\n");
                int lc = 0;
                for (LoanNode *ln = sys->active_loans; ln; ln = ln->next) {
                    if (str_casecmp(ln->student_id, me->student_id) == 0) {
                        Book *b = book_find(&sys->books, ln->book_id);
                        printf("  Loan #%d | [%s] %s | Borrowed: %s\n",
                               ln->loan_id, ln->book_id, b ? b->title : "Unknown", ln->issue_date);
                        lc++;
                    }
                }
                if (lc == 0) printf("  (None)\n");

                printf("\n--- My Book Reservations & Offers ---\n");
                int rc = 0;
                for (size_t i = 0; i < sys->books.bucket_count; i++) {
                    for (BookHashNode *bn = sys->books.buckets[i]; bn; bn = bn->next) {
                        ReservationNode *rn = res_queue_find_by_student(&bn->book->reservations,
                                                                        me->student_id);
                        if (rn) {
                            printf("  Res #%d | [%s] %s | %s\n",
                                   rn->res_id, bn->book->book_id, bn->book->title,
                                   res_status_to_str(rn->status));
                            rc++;
                        }
                    }
                }
                if (rc == 0) printf("  (None)\n");
                break;
            }
            case 2:
                ui_search_book(sys);
                break;
            case 3:
                display_books_sorted_by_title(sys);
                break;
            case 4: {
                char bid[MAX_ID_LEN];
                if (!read_nonempty_line("Enter Book ID to borrow/reserve: ", bid, sizeof(bid))) break;
                int res = system_issue_book(sys, me->student_id, bid, 1);
                if (res == -2) {
                    printf("  [!] Book '%s' not found.\n", bid);
                } else if (res == -3) {
                    printf("  [!] You already hold a copy of book '%s'.\n", bid);
                } else if (res == -4) {
                    printf("  [i] 0 copies available right now.\n");
                    int confirm = 0;
                    if (read_int_range("  Place a reservation on the waiting list? (1=Yes, 0=No): ",
                                       0, 1, &confirm) && confirm == 1) {
                        int rid = system_place_reservation(sys, me->student_id, bid);
                        if (rid > 0) {
                            printf("  [OK] Placed in FIFO waiting list! Reservation ID: #%d.\n", rid);
                        } else if (rid == -4) {
                            printf("  [!] You are already in the waiting list for this book.\n");
                        } else {
                            printf("  [!] Could not place reservation (code %d).\n", rid);
                        }
                    }
                }
                break;
            }
            case 5: {
                char bid[MAX_ID_LEN];
                if (!read_nonempty_line("Enter Book ID to return: ", bid, sizeof(bid))) break;
                int res = system_return_book(sys, me->student_id, bid, 1);
                if (res == -1) printf("  [!] Book '%s' not found.\n", bid);
                else if (res == -2) printf("  [!] You do not have '%s' borrowed.\n", bid);
                break;
            }
            case 6: {
                char bid[MAX_ID_LEN];
                if (!read_nonempty_line("Enter Book ID of your offer: ", bid, sizeof(bid))) break;
                Book *b = book_find(&sys->books, bid);
                if (!b) { printf("  [!] Book not found.\n"); break; }
                ReservationNode *rn = res_queue_find_by_student(&b->reservations, me->student_id);
                if (!rn || rn->status != RES_OFFERED) {
                    printf("  [!] You do not have an active READY OFFER for '%s'.\n", b->title);
                    break;
                }
                int act = 0;
                if (!read_int_range("  1=Accept & Borrow, 2=Decline Offer: ", 1, 2, &act)) break;
                if (act == 1) {
                    system_issue_book(sys, me->student_id, b->book_id, 1);
                } else {
                    system_cancel_reservation(sys, b->book_id, rn->res_id, me->student_id, 1);
                }
                break;
            }
            case 7: {
                char bid[MAX_ID_LEN];
                int rid = 0;
                if (!read_nonempty_line("Enter Book ID: ", bid, sizeof(bid))) break;
                if (!read_int_range("Enter your Reservation ID: ", 1, 100000000, &rid)) break;
                int res = system_cancel_reservation(sys, bid, rid, me->student_id, 1);
                if (res == -1) printf("  [!] Book not found.\n");
                else if (res == -2) printf("  [!] Reservation #%d not found for that book.\n", rid);
                else if (res == -3) printf("  [!] That reservation belongs to another student.\n");
                break;
            }
            case 8: {
                char cat[MAX_CAT_LEN], desc[MAX_DESC_LEN];
                int prio = 2;
                if (!ui_pick_complaint_category(cat, sizeof(cat))) break;
                if (!read_nonempty_line("  Describe the issue: ", desc, sizeof(desc))) break;
                if (!read_int_range("  Priority (1=Low, 2=Medium, 3=High, 4=Critical): ",
                                    1, 4, &prio)) break;
                int cid = system_submit_complaint(sys, me->student_id, cat, desc,
                                                  (ComplaintPriority)prio);
                if (cid > 0) {
                    printf("  [OK] Complaint submitted! Complaint ID: #%d (%s).\n",
                           cid, priority_to_str((ComplaintPriority)prio));
                }
                break;
            }
            case 9: {
                printf("\n--- My Complaints ---\n");
                int found = 0;
                for (size_t i = 0; i < sys->complaints.size; i++) {
                    const Complaint *c = sys->complaints.items[i];
                    if (str_casecmp(c->student_id, me->student_id) == 0) {
                        if (found == 0) print_complaint_header();
                        print_complaint_row(c);
                        found++;
                    }
                }
                if (found == 0) printf("  (No complaints filed.)\n");
                break;
            }
        }
    }
}

/* --- Admin Submenus --- */
static void admin_student_menu(CampusSystem *sys) {
    while (1) {
        printf("\n--- Admin: Student Management ---\n");
        printf("1. Register New Student\n");
        printf("2. Update Student Details\n");
        printf("3. Remove Student\n");
        printf("4. Lookup Student by ID (Hash Table O(1))\n");
        printf("5. Display Students Sorted (Name / Dept / CGPA)\n");
        printf("0. Back\n");
        int ch = 0;
        if (!read_int_range("Choice: ", 0, 5, &ch)) return;
        if (ch == 0) break;

        switch (ch) {
            case 1: {
                Student s;
                if (!read_nonempty_line("Student ID: ", s.student_id, sizeof(s.student_id))) break;
                if (student_find(&sys->students, s.student_id)) {
                    printf("  [!] Student ID '%s' already exists.\n", s.student_id);
                    break;
                }
                if (!read_nonempty_line("Full Name: ", s.name, sizeof(s.name))) break;
                if (!read_nonempty_line("Department: ", s.department, sizeof(s.department))) break;
                if (!read_double_range("CGPA (0.0 - 10.0): ", 0.0, 10.0, &s.cgpa)) break;
                if (!read_int_range("Year of Study (1 - 6): ", 1, 6, &s.year)) break;
                if (!read_nonempty_line("Email: ", s.email, sizeof(s.email))) break;
                student_insert(&sys->students, &s);
                printf("  [OK] Student '%s' registered.\n", s.name);
                break;
            }
            case 2: {
                char sid[MAX_ID_LEN];
                if (!read_nonempty_line("Enter Student ID to update: ", sid, sizeof(sid))) break;
                Student *s = student_find(&sys->students, sid);
                if (!s) { printf("  [!] Student not found.\n"); break; }
                printf("Updating %s (%s). Leave blank to keep existing value.\n",
                       s->name, s->student_id);
                char buf[MAX_NAME_LEN];
                if (read_line("New Name: ", buf, sizeof(buf)) && buf[0]) {
                    safe_copy(s->name, buf, MAX_NAME_LEN);
                }
                if (read_line("New Dept: ", buf, sizeof(buf)) && buf[0]) {
                    safe_copy(s->department, buf, MAX_DEPT_LEN);
                }
                if (read_line("New Email: ", buf, sizeof(buf)) && buf[0]) {
                    safe_copy(s->email, buf, MAX_EMAIL_LEN);
                }
                if (read_line("New CGPA (blank to keep): ", buf, sizeof(buf)) && buf[0]) {
                    char *endp = NULL;
                    double v = strtod(buf, &endp);
                    if (endp && *endp == '\0' && v >= 0.0 && v <= 10.0) s->cgpa = v;
                    else printf("  [!] Invalid CGPA ignored; kept %.2f.\n", s->cgpa);
                }
                if (read_line("New Year (blank to keep): ", buf, sizeof(buf)) && buf[0]) {
                    char *endp = NULL;
                    long y = strtol(buf, &endp, 10);
                    if (endp && *endp == '\0' && y >= 1 && y <= 6) s->year = (int)y;
                    else printf("  [!] Invalid Year ignored; kept %d.\n", s->year);
                }
                printf("  [OK] Student record updated.\n");
                break;
            }
            case 3: {
                char sid[MAX_ID_LEN];
                if (!read_nonempty_line("Enter Student ID to remove: ", sid, sizeof(sid))) break;
                int res = system_remove_student(sys, sid);
                if (res == -1) printf("  [!] Student not found.\n");
                else if (res == 0) printf("  [!] Cannot remove: student has unreturned library books.\n");
                else printf("  [OK] Student '%s' removed (pending reservations cleared).\n", sid);
                break;
            }
            case 4: {
                char sid[MAX_ID_LEN];
                if (!read_nonempty_line("Enter Student ID: ", sid, sizeof(sid))) break;
                Student *s = student_find(&sys->students, sid);
                if (!s) { printf("  [!] Student not found.\n"); break; }
                print_student_header();
                print_student_row(s);
                break;
            }
            case 5: {
                int sf = 1;
                if (read_int_range("Sort by: 1=Name, 2=Department, 3=CGPA: ", 1, 3, &sf)) {
                    display_students_sorted(sys, (StudentSortField)sf);
                }
                break;
            }
        }
    }
}

static void admin_library_menu(CampusSystem *sys) {
    while (1) {
        printf("\n--- Admin: Library Catalog & Borrowing ---\n");
        printf("1. Add New Book\n");
        printf("2. Update Book Details / Copies\n");
        printf("3. Remove Book\n");
        printf("4. Display Full Catalog (Sorted by Title)\n");
        printf("5. Search Book (ID / Title Prefix / Keyword)\n");
        printf("6. Issue Book to Student\n");
        printf("7. Accept Returned Book (Auto-checks Waiting List)\n");
        printf("8. View All Active Borrowings\n");
        printf("0. Back\n");
        int ch = 0;
        if (!read_int_range("Choice: ", 0, 8, &ch)) return;
        if (ch == 0) break;

        switch (ch) {
            case 1: {
                char bid[MAX_ID_LEN], title[MAX_TITLE_LEN], auth[MAX_NAME_LEN], cat[MAX_CAT_LEN];
                int copies = 1;
                if (!read_nonempty_line("Book ID: ", bid, sizeof(bid))) break;
                if (book_find(&sys->books, bid)) {
                    printf("  [!] Book ID '%s' already exists.\n", bid);
                    break;
                }
                if (!read_nonempty_line("Title: ", title, sizeof(title))) break;
                if (!read_nonempty_line("Author: ", auth, sizeof(auth))) break;
                if (!read_nonempty_line("Category: ", cat, sizeof(cat))) break;
                if (!read_int_range("Total Copies (>= 0): ", 0, 10000, &copies)) break;
                system_add_book(sys, bid, title, auth, cat, copies);
                printf("  [OK] Book '%s' added.\n", title);
                break;
            }
            case 2: {
                char bid[MAX_ID_LEN];
                if (!read_nonempty_line("Enter Book ID to update: ", bid, sizeof(bid))) break;
                Book *b = book_find(&sys->books, bid);
                if (!b) { printf("  [!] Book not found.\n"); break; }
                printf("Updating '%s' (Total=%d, Avail=%d, Held=%d). Blank keeps existing.\n",
                       b->title, b->total_copies, b->available_copies, b->held_copies);
                char title[MAX_TITLE_LEN], auth[MAX_NAME_LEN], cat[MAX_CAT_LEN], cbuf[32];
                read_line("New Title: ", title, sizeof(title));
                read_line("New Author: ", auth, sizeof(auth));
                read_line("New Category: ", cat, sizeof(cat));
                int new_total = b->total_copies;
                if (read_line("New Total Copies: ", cbuf, sizeof(cbuf)) && cbuf[0]) {
                    char *endp = NULL;
                    long v = strtol(cbuf, &endp, 10);
                    while (endp && *endp && isspace((unsigned char)*endp)) endp++;
                    if (endp && *endp == '\0' && v >= 0) new_total = (int)v;
                    else printf("  [!] Invalid copy count ignored; kept %d.\n", b->total_copies);
                }
                if (!system_update_book(sys, b, title, auth, cat, new_total, 1)) {
                    printf("  [!] Cannot reduce total copies below active issued + held copies (%d).\n",
                           loan_count_for_book(sys, b->book_id) + b->held_copies);
                } else {
                    printf("  [OK] Book updated.\n");
                }
                break;
            }
            case 3: {
                char bid[MAX_ID_LEN];
                if (!read_nonempty_line("Enter Book ID to remove: ", bid, sizeof(bid))) break;
                int res = system_remove_book(sys, bid);
                if (res == -1) printf("  [!] Book not found.\n");
                else if (res == 0) printf("  [!] Cannot remove: copies are currently borrowed.\n");
                else printf("  [OK] Book removed.\n");
                break;
            }
            case 4:
                display_books_sorted_by_title(sys);
                break;
            case 5:
                ui_search_book(sys);
                break;
            case 6: {
                char sid[MAX_ID_LEN], bid[MAX_ID_LEN];
                if (!read_nonempty_line("Student ID: ", sid, sizeof(sid))) break;
                if (!read_nonempty_line("Book ID: ", bid, sizeof(bid))) break;
                int res = system_issue_book(sys, sid, bid, 1);
                if (res == -1) printf("  [!] Student '%s' is not registered.\n", sid);
                else if (res == -2) printf("  [!] Book '%s' not found.\n", bid);
                else if (res == -3) printf("  [!] Student already borrowed this book.\n");
                else if (res == -4) printf("  [!] 0 copies available. Add to reservation queue instead.\n");
                break;
            }
            case 7: {
                char sid[MAX_ID_LEN], bid[MAX_ID_LEN];
                if (!read_nonempty_line("Student ID returning book: ", sid, sizeof(sid))) break;
                if (!read_nonempty_line("Book ID: ", bid, sizeof(bid))) break;
                int res = system_return_book(sys, sid, bid, 1);
                if (res == -1) printf("  [!] Book '%s' not found.\n", bid);
                else if (res == -2) printf("  [!] No active loan found for %s -> %s.\n", sid, bid);
                break;
            }
            case 8: {
                printf("\n--- Active Borrowings (%zu) ---\n", sys->loan_count);
                if (sys->loan_count == 0) {
                    printf("  (No active loans.)\n");
                    break;
                }
                printf("  %-7s %-10s %-20s %-9s %-26s %-16s\n",
                       "LoanID", "StudentID", "Student Name", "BookID", "Title", "Issued On");
                printf("  ---------------------------------------------------------------------------------------------\n");
                for (LoanNode *ln = sys->active_loans; ln; ln = ln->next) {
                    Student *s = student_find(&sys->students, ln->student_id);
                    Book *b = book_find(&sys->books, ln->book_id);
                    printf("  %-7d %-10s %-20.20s %-9s %-26.26s %-16s\n",
                           ln->loan_id, ln->student_id, s ? s->name : "?",
                           ln->book_id, b ? b->title : "?", ln->issue_date);
                }
                break;
            }
        }
    }
}

static void admin_reservation_menu(CampusSystem *sys) {
    while (1) {
        printf("\n--- Admin: Book Reservations & Waiting Lists ---\n");
        printf("1. View Waiting List for a Book\n");
        printf("2. Add Reservation for Student\n");
        printf("3. Confirm Pickup (Issue Offered Book)\n");
        printf("4. Cancel Invalid / Cancelled Reservation\n");
        printf("0. Back\n");
        int ch = 0;
        if (!read_int_range("Choice: ", 0, 4, &ch)) return;
        if (ch == 0) break;

        switch (ch) {
            case 1: {
                char bid[MAX_ID_LEN];
                if (!read_nonempty_line("Enter Book ID: ", bid, sizeof(bid))) break;
                Book *b = book_find(&sys->books, bid);
                if (!b) printf("  [!] Book not found.\n");
                else display_book_waiting_list(sys, b);
                break;
            }
            case 2: {
                char sid[MAX_ID_LEN], bid[MAX_ID_LEN];
                if (!read_nonempty_line("Student ID: ", sid, sizeof(sid))) break;
                if (!read_nonempty_line("Book ID: ", bid, sizeof(bid))) break;
                int rid = system_place_reservation(sys, sid, bid);
                if (rid > 0) printf("  [OK] Reservation #%d added to FIFO queue.\n", rid);
                else if (rid == -1) printf("  [!] Student not registered.\n");
                else if (rid == -2) printf("  [!] Book not found.\n");
                else if (rid == -3) printf("  [!] Student already holds this book.\n");
                else if (rid == -4) printf("  [!] Student already has a reservation for this book.\n");
                else if (rid == -5) printf("  [!] Book has available copies; issue directly instead.\n");
                break;
            }
            case 3: {
                char bid[MAX_ID_LEN], sid[MAX_ID_LEN];
                if (!read_nonempty_line("Book ID: ", bid, sizeof(bid))) break;
                Book *b = book_find(&sys->books, bid);
                if (!b) { printf("  [!] Book not found.\n"); break; }
                display_book_waiting_list(sys, b);
                if (!read_nonempty_line("Student ID to issue offered copy: ", sid, sizeof(sid))) break;
                ReservationNode *rn = res_queue_find_by_student(&b->reservations, sid);
                if (!rn || rn->status != RES_OFFERED) {
                    printf("  [!] No OFFERED hold found for %s on this book.\n", sid);
                } else {
                    system_issue_book(sys, sid, b->book_id, 1);
                }
                break;
            }
            case 4: {
                char bid[MAX_ID_LEN];
                int rid = 0;
                if (!read_nonempty_line("Book ID: ", bid, sizeof(bid))) break;
                Book *b = book_find(&sys->books, bid);
                if (!b) { printf("  [!] Book not found.\n"); break; }
                display_book_waiting_list(sys, b);
                if (b->reservations.count == 0) break;
                if (!read_int_range("Enter Reservation ID to cancel: ", 1, 100000000, &rid)) break;
                int res = system_cancel_reservation(sys, b->book_id, rid, NULL, 1);
                if (res == -2) printf("  [!] Reservation #%d not found.\n", rid);
                break;
            }
        }
    }
}

static void admin_complaint_menu(CampusSystem *sys) {
    while (1) {
        printf("\n--- Admin: Maintenance Complaints (Max-Heap Priority Queue) ---\n");
        printf("1. View Pending Complaints (Priority + FIFO Order)\n");
        printf("2. Select & Process Next Highest-Priority Complaint\n");
        printf("3. Update Any Complaint Status by ID\n");
        printf("4. View All Complaints (Sorted by Priority or Status)\n");
        printf("0. Back\n");
        int ch = 0;
        if (!read_int_range("Choice: ", 0, 4, &ch)) return;
        if (ch == 0) break;

        switch (ch) {
            case 1:
                display_complaints_sorted(sys, CSORT_BY_PRIORITY, 1);
                break;
            case 2: {
                Complaint *top = heap_peek(&sys->pending_heap);
                if (!top) {
                    printf("  [i] No pending complaints in the queue!\n");
                    break;
                }
                printf("\nNext Highest-Priority Pending Complaint:\n");
                print_complaint_header();
                print_complaint_row(top);
                printf("  Full Description: %s\n", top->description);
                int act = 0;
                if (read_int_range("  Set status: 1=In Progress, 2=Resolved, 0=Keep Pending: ",
                                   0, 2, &act) && act != 0) {
                    system_update_complaint_status(sys, top->complaint_id,
                        (act == 1) ? COMP_IN_PROGRESS : COMP_RESOLVED);
                    printf("  [OK] Complaint #%d updated to %s.\n",
                           top->complaint_id, comp_status_to_str(top->status));
                }
                break;
            }
            case 3: {
                int cid = 0, st = 0;
                if (!read_int_range("Enter Complaint ID: ", 1, 100000000, &cid)) break;
                Complaint *c = comp_list_find(&sys->complaints, cid);
                if (!c) { printf("  [!] Complaint #%d not found.\n", cid); break; }
                print_complaint_header();
                print_complaint_row(c);
                if (!read_int_range("New Status (0=Pending, 1=In Progress, 2=Resolved): ",
                                    0, 2, &st)) break;
                system_update_complaint_status(sys, cid, (ComplaintStatus)st);
                printf("  [OK] Complaint #%d set to %s.\n",
                       cid, comp_status_to_str((ComplaintStatus)st));
                break;
            }
            case 4: {
                int sf = 1;
                if (read_int_range("Sort by: 1=Priority, 2=Status: ", 1, 2, &sf)) {
                    display_complaints_sorted(sys, (ComplaintSortField)sf, 0);
                }
                break;
            }
        }
    }
}

static void admin_reports_persistence_menu(CampusSystem *sys) {
    while (1) {
        printf("\n--- Admin: Reports & Data Persistence ---\n");
        printf("1. System Summary Report\n");
        printf("2. Sorted Students Report\n");
        printf("3. Sorted Library Catalog (by Title)\n");
        printf("4. Sorted Complaints Report\n");
        printf("5. All Non-Empty Reservation Waiting Lists\n");
        printf("6. Save All Records to CSV Files\n");
        printf("7. Reload Records from CSV Files\n");
        printf("8. Load Demo Sample Data (Resets current records)\n");
        printf("0. Back\n");
        int ch = 0;
        if (!read_int_range("Choice: ", 0, 8, &ch)) return;
        if (ch == 0) break;

        switch (ch) {
            case 1:
                display_system_summary(sys);
                break;
            case 2: {
                int sf = 1;
                if (read_int_range("Sort Students by: 1=Name, 2=Department, 3=CGPA: ", 1, 3, &sf)) {
                    display_students_sorted(sys, (StudentSortField)sf);
                }
                break;
            }
            case 3:
                display_books_sorted_by_title(sys);
                break;
            case 4: {
                int cf = 1;
                if (read_int_range("Sort Complaints by: 1=Priority, 2=Status: ", 1, 2, &cf)) {
                    display_complaints_sorted(sys, (ComplaintSortField)cf, 0);
                }
                break;
            }
            case 5: {
                int any = 0;
                for (size_t i = 0; i < sys->books.bucket_count; i++) {
                    for (BookHashNode *bn = sys->books.buckets[i]; bn; bn = bn->next) {
                        if (bn->book->reservations.count > 0) {
                            display_book_waiting_list(sys, bn->book);
                            any = 1;
                        }
                    }
                }
                if (!any) printf("\n  (No active waiting lists across any book.)\n");
                break;
            }
            case 6:
                if (system_save_all(sys)) printf("  [OK] All records saved to CSV files.\n");
                else printf("  [!] Failed to write CSV files.\n");
                break;
            case 7:
                if (system_load_all(sys)) printf("  [OK] Reloaded records from CSV files.\n");
                else printf("  [!] No saved CSV files found.\n");
                break;
            case 8: {
                int confirm = 0;
                if (read_int_range("  Replace current records with demo sample data? (1=Yes, 0=No): ",
                                   0, 1, &confirm) && confirm == 1) {
                    system_seed_sample_data(sys);
                    printf("  [OK] Sample dataset loaded (5 students, 4 books, loans, queue, complaints).\n");
                }
                break;
            }
        }
    }
}

static void admin_portal(CampusSystem *sys) {
    while (1) {
        printf("\n=== ADMINISTRATOR PORTAL ===\n");
        printf("1. Student Management\n");
        printf("2. Library Catalog & Borrowing\n");
        printf("3. Book Reservations & Waiting Lists\n");
        printf("4. Maintenance Complaints\n");
        printf("5. Reports & Data Persistence\n");
        printf("6. Run Comparative Performance Benchmark (clock())\n");
        printf("0. Back to Role Menu\n");
        int ch = 0;
        if (!read_int_range("Select option: ", 0, 6, &ch)) return;
        if (ch == 0) break;

        switch (ch) {
            case 1: admin_student_menu(sys); break;
            case 2: admin_library_menu(sys); break;
            case 3: admin_reservation_menu(sys); break;
            case 4: admin_complaint_menu(sys); break;
            case 5: admin_reports_persistence_menu(sys); break;
            case 6:
                run_performance_benchmark();
                press_enter();
                break;
        }
    }
}

/* ============================================================================
 * 11. PROGRAM ENTRY POINT
 * ============================================================================ */

int main(int argc, char **argv) {
    if (argc > 1 && (strcmp(argv[1], "--benchmark") == 0 ||
                     strcmp(argv[1], "-b") == 0 ||
                     strcmp(argv[1], "benchmark") == 0)) {
        run_performance_benchmark();
        return 0;
    }

    CampusSystem sys;
    system_init(&sys, INITIAL_BUCKETS);

    printf("============================================================\n");
    printf("   CampusAssist - Integrated Campus Management System (C)   \n");
    printf("============================================================\n");
    if (system_load_all(&sys)) {
        printf("  [Startup] Loaded saved records (%zu students, %zu books, %zu loans, %zu complaints).\n",
               sys.students.count, sys.books.count, sys.loan_count, sys.complaints.size);
    } else {
        printf("  [Startup] No prior CSV data found. Starting fresh.\n");
        printf("  Tip: Enter Administrator Portal -> Reports -> Load Demo Sample Data.\n");
    }

    while (1) {
        printf("\n=== MAIN ROLE SELECTION ===\n");
        printf("1. Student Portal\n");
        printf("2. Administrator Portal\n");
        printf("3. Run Performance Benchmark (100 / 1,000 / 10,000 records)\n");
        printf("0. Save & Exit\n");

        int role = 0;
        if (!read_int_range("Select role: ", 0, 3, &role)) break;
        if (role == 0) break;

        if (role == 1) {
            student_portal(&sys);
        } else if (role == 2) {
            admin_portal(&sys);
        } else if (role == 3) {
            run_performance_benchmark();
            press_enter();
        }
    }

    if (system_save_all(&sys)) {
        printf("\n[Shutdown] Records saved to CSV files. Goodbye!\n");
    } else {
        printf("\n[Shutdown] Warning: Could not save CSV files. Goodbye!\n");
    }
    system_free(&sys);
    return 0;
}
