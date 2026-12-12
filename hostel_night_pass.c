/*
 * Hostel Night Pass Register
 * --------------------------
 * Features:
 *   1. Issue a night pass (out time = now, expected return entered by warden)
 *   2. Mark a student as returned (detects late returns)
 *   3. View all passes
 *   4. Search passes by roll number
 *   5. View students currently out (flags overdue ones)
 *
 * Data is stored in a binary file: nightpass.dat
 *
 * Compile:  gcc hostel_night_pass.c -o nightpass
 * Run:      ./nightpass
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define DATA_FILE "nightpass.dat"

#define STATUS_OUT      0
#define STATUS_RETURNED 1

typedef struct {
    int    passId;
    char   rollNo[20];
    char   name[50];
    char   room[10];
    char   reason[100];
    time_t outTime;
    time_t expectedReturn;
    time_t actualReturn;
    int    status;
} Pass;

/* ---------- helpers ---------- */

static void readLine(const char *prompt, char *buf, size_t size) {
    printf("%s", prompt);
    if (fgets(buf, (int)size, stdin) == NULL) {
        buf[0] = '\0';
        return;
    }
    buf[strcspn(buf, "\n")] = '\0';
}

static int readInt(const char *prompt) {
    char line[32];
    readLine(prompt, line, sizeof line);
    return atoi(line);
}

static void formatTime(time_t t, char *out, size_t size) {
    if (t == 0) {
        snprintf(out, size, "-");
        return;
    }
    struct tm *tmv = localtime(&t);
    strftime(out, size, "%d-%m-%Y %H:%M", tmv);
}

static int nextPassId(void) {
    FILE *fp = fopen(DATA_FILE, "rb");
    Pass p;
    int maxId = 0;
    if (!fp) return 1;
    while (fread(&p, sizeof p, 1, fp) == 1)
        if (p.passId > maxId) maxId = p.passId;
    fclose(fp);
    return maxId + 1;
}

static void printHeader(void) {
    printf("\n%-5s %-12s %-18s %-6s %-16s %-16s %-16s %-9s\n",
           "ID", "Roll No", "Name", "Room", "Out Time",
           "Expected Return", "Actual Return", "Status");
    printf("--------------------------------------------------------------"
           "-------------------------------------\n");
}

static void printPass(const Pass *p) {
    char out[32], exp[32], act[32];
    const char *status;
    time_t now = time(NULL);

    formatTime(p->outTime, out, sizeof out);
    formatTime(p->expectedReturn, exp, sizeof exp);
    formatTime(p->actualReturn, act, sizeof act);

    if (p->status == STATUS_RETURNED)
        status = (p->actualReturn > p->expectedReturn) ? "LATE" : "On time";
    else
        status = (now > p->expectedReturn) ? "OVERDUE" : "Out";

    printf("%-5d %-12s %-18s %-6s %-16s %-16s %-16s %-9s\n",
           p->passId, p->rollNo, p->name, p->room, out, exp, act, status);
}

/* Parse "DD-MM-YYYY HH:MM" into time_t. Returns 0 on failure. */
static time_t parseDateTime(const char *s) {
    int d, m, y, hh, mm;
    struct tm t = {0};
    if (sscanf(s, "%d-%d-%d %d:%d", &d, &m, &y, &hh, &mm) != 5) return 0;
    if (d < 1 || d > 31 || m < 1 || m > 12 || hh < 0 || hh > 23 ||
        mm < 0 || mm > 59)
        return 0;
    t.tm_mday  = d;
    t.tm_mon   = m - 1;
    t.tm_year  = y - 1900;
    t.tm_hour  = hh;
    t.tm_min   = mm;
    t.tm_isdst = -1;
    return mktime(&t);
}

/* Returns 1 if the student already has an open (not returned) pass. */
static int hasOpenPass(const char *rollNo) {
    FILE *fp = fopen(DATA_FILE, "rb");
    Pass p;
    int found = 0;
    if (!fp) return 0;
    while (fread(&p, sizeof p, 1, fp) == 1) {
        if (strcmp(p.rollNo, rollNo) == 0 && p.status == STATUS_OUT) {
            found = 1;
            break;
        }
    }
    fclose(fp);
    return found;
}

/* ---------- features ---------- */

static void issuePass(void) {
    Pass p;
    char buf[64];

    memset(&p, 0, sizeof p);
    printf("\n--- Issue Night Pass ---\n");

    readLine("Roll number      : ", p.rollNo, sizeof p.rollNo);
    if (p.rollNo[0] == '\0') {
        printf("Roll number cannot be empty.\n");
        return;
    }
    if (hasOpenPass(p.rollNo)) {
        printf("This student already has a pass that is still open.\n");
        return;
    }

    readLine("Student name     : ", p.name, sizeof p.name);
    readLine("Room number      : ", p.room, sizeof p.room);
    readLine("Reason           : ", p.reason, sizeof p.reason);

    readLine("Expected return (DD-MM-YYYY HH:MM): ", buf, sizeof buf);
    p.expectedReturn = parseDateTime(buf);
    p.outTime = time(NULL);

    if (p.expectedReturn == 0 || p.expectedReturn <= p.outTime) {
        printf("Invalid return time. It must be a valid future date/time.\n");
        return;
    }

    p.passId = nextPassId();
    p.status = STATUS_OUT;
    p.actualReturn = 0;

    FILE *fp = fopen(DATA_FILE, "ab");
    if (!fp) {
        perror("Cannot open data file");
        return;
    }
    fwrite(&p, sizeof p, 1, fp);
    fclose(fp);

    printf("Pass issued successfully. Pass ID: %d\n", p.passId);
}

static void markReturn(void) {
    int id = readInt("\nEnter pass ID to mark as returned: ");
    FILE *fp = fopen(DATA_FILE, "r+b");
    Pass p;
    int found = 0;

    if (!fp) {
        printf("No records found.\n");
        return;
    }

    while (fread(&p, sizeof p, 1, fp) == 1) {
        if (p.passId == id) {
            found = 1;
            if (p.status == STATUS_RETURNED) {
                printf("This student is already marked as returned.\n");
                break;
            }
            p.actualReturn = time(NULL);
            p.status = STATUS_RETURNED;

            fseek(fp, -(long)sizeof p, SEEK_CUR);
            fwrite(&p, sizeof p, 1, fp);

            if (p.actualReturn > p.expectedReturn) {
                double mins = difftime(p.actualReturn, p.expectedReturn) / 60.0;
                printf("Return recorded. LATE by %.0f minute(s).\n", mins);
            } else {
                printf("Return recorded. Student returned on time.\n");
            }
            break;
        }
    }
    if (!found) printf("No pass found with ID %d.\n", id);
    fclose(fp);
}

static void viewAll(void) {
    FILE *fp = fopen(DATA_FILE, "rb");
    Pass p;
    int count = 0;

    if (!fp) {
        printf("\nNo records found.\n");
        return;
    }
    printHeader();
    while (fread(&p, sizeof p, 1, fp) == 1) {
        printPass(&p);
        count++;
    }
    fclose(fp);
    if (count == 0) printf("(register is empty)\n");
    else printf("\nTotal passes: %d\n", count);
}

static void searchByRoll(void) {
    char roll[20];
    FILE *fp;
    Pass p;
    int count = 0;

    readLine("\nEnter roll number: ", roll, sizeof roll);
    fp = fopen(DATA_FILE, "rb");
    if (!fp) {
        printf("No records found.\n");
        return;
    }
    printHeader();
    while (fread(&p, sizeof p, 1, fp) == 1) {
        if (strcmp(p.rollNo, roll) == 0) {
            printPass(&p);
            printf("      Reason: %s\n", p.reason);
            count++;
        }
    }
    fclose(fp);
    if (count == 0) printf("No passes found for %s.\n", roll);
}

static void viewCurrentlyOut(void) {
    FILE *fp = fopen(DATA_FILE, "rb");
    Pass p;
    int count = 0;

    if (!fp) {
        printf("\nNo records found.\n");
        return;
    }
    printHeader();
    while (fread(&p, sizeof p, 1, fp) == 1) {
        if (p.status == STATUS_OUT) {
            printPass(&p);
            count++;
        }
    }
    fclose(fp);
    if (count == 0) printf("(no students are currently out)\n");
    else printf("\nStudents currently out: %d\n", count);
}

/* ---------- main ---------- */

int main(void) {
    int choice;

    do {
        printf("\n===== HOSTEL NIGHT PASS REGISTER =====\n");
        printf("1. Issue night pass\n");
        printf("2. Mark student returned\n");
        printf("3. View all passes\n");
        printf("4. Search by roll number\n");
        printf("5. View students currently out\n");
        printf("0. Exit\n");
        choice = readInt("Enter choice: ");

        switch (choice) {
            case 1: issuePass();        break;
            case 2: markReturn();       break;
            case 3: viewAll();          break;
            case 4: searchByRoll();     break;
            case 5: viewCurrentlyOut(); break;
            case 0: printf("Goodbye!\n"); break;
            default: printf("Invalid choice. Try again.\n");
        }
    } while (choice != 0);

    return 0;
}
