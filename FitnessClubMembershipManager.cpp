#include <windows.h>
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <cstdio>
#include <iomanip>
#include <cstring>
// Bring standard library elements into the global namespace
using namespace std;
const string DB_FILE    = "members.csv";
const string TEMP_FILE  = "members_temp.csv";
const string CSV_HEADER = "MemberID,FullName,SubscriptionTier,JoinDate,ExpiryDate,Status,PaymentMethod,Phone,Email";
const char* COM_PORT   = "\\\\.\\COM13";
const DWORD  BAUD_RATE  = CBR_115200;
const string SECRET_KEY = "ACCESS_123";
string trim(const string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    size_t b = s.find_last_not_of(" \t\r\n");
    return (a == string::npos) ? "" : s.substr(a, b - a + 1);
}
vector<string> parseCSV(const string& line) {
    vector<string> fields;
    stringstream ss(line);
    string f;
    while (getline(ss, f, ','))
        fields.push_back(trim(f));
    return fields;
}
void printRecord(const string& line) {
    vector<string> v = parseCSV(line);
    if (v.size() >= 9) {
        cout << "   Member ID      : " << v[0] << "\n";
        cout << "   Full Name      : " << v[1] << "\n";
        cout << "   Subscription   : " << v[2] << "\n";
        cout << "   Join Date      : " << v[3] << "\n";
        cout << "   Expiry Date    : " << v[4] << "\n";
        cout << "   Status         : " << v[5] << "\n";
        cout << "   Payment Method : " << v[6] << "\n";
        cout << "   Phone          : " << v[7] << "\n";
        cout << "   Email          : " << v[8] << "\n";
    }
}
HANDLE openSerialPort(const char* port) {
    HANDLE h = CreateFile(port, GENERIC_READ | GENERIC_WRITE, 0, NULL,
                          OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return h;
    DCB dcb;
    memset(&dcb, 0, sizeof(dcb));
    dcb.DCBlength = sizeof(dcb);
    GetCommState(h, &dcb);
    dcb.BaudRate = BAUD_RATE;
    dcb.ByteSize = 8;
    dcb.StopBits = ONESTOPBIT;
    dcb.Parity   = NOPARITY;
    SetCommState(h, &dcb);
    COMMTIMEOUTS t;
    memset(&t, 0, sizeof(t));
    t.ReadIntervalTimeout         = 50;
    t.ReadTotalTimeoutConstant    = 5000;
    t.ReadTotalTimeoutMultiplier = 10;
    SetCommTimeouts(h, &t);
    return h;
}
string readSerialLine(HANDLE hSerial) {
    string result = "";
    char ch = 0;
    DWORD bytesRead = 0;
    while (true) {
        bytesRead = 0;
        if (!ReadFile(hSerial, &ch, 1, &bytesRead, NULL) || bytesRead == 0)
            break;
        if (ch == '\n') break;
        if (ch != '\r') result += ch;
    }
    return trim(result);
}
string getIDFromESP32(HANDLE hSerial) {
    PurgeComm(hSerial, PURGE_RXCLEAR | PURGE_TXCLEAR);
    const char* cmd = "SEND_KEY\n";
    DWORD written = 0;
    if (!WriteFile(hSerial, cmd, (DWORD)strlen(cmd), &written, NULL)
        || written != (DWORD)strlen(cmd)) {
        cerr << "[ERROR] Could not send SEND_KEY.\n";
        return "";
    }
    for (int attempt = 0; attempt < 5; attempt++) {
        string line = readSerialLine(hSerial);
        if (line.empty()) continue;
        size_t colon = line.find(':');
        if (colon == string::npos) continue;
        string receivedKey = line.substr(0, colon);
        string memberID    = line.substr(colon + 1);
        if (receivedKey != SECRET_KEY) {
            cerr << "[AUTH FAIL] Wrong secret key received.\n";
            return "";
        }
        if (memberID.length() == 6 &&
            memberID.substr(0, 3) == "MEM" &&
            isdigit((unsigned char)memberID[3]) &&
            isdigit((unsigned char)memberID[4]) &&
            isdigit((unsigned char)memberID[5])) {
            cout << "  [AUTH OK] Secret key verified. Member ID: " << memberID << "\n";
            return memberID;
        }
    }
    cerr << "[FAIL] No valid Member ID received from ESP32.\n";
    return "";
}
void initializeDatabase() {
    ifstream check(DB_FILE.c_str());
    if (!check.good()) {
        ofstream f(DB_FILE.c_str());
        if (f.is_open()) {
            f << CSV_HEADER << "\n";
            f.close();
            cout << "[INFO] Database created: " << DB_FILE << "\n";
        }
    } else {
        check.close();
        cout << "[INFO] Database loaded: " << DB_FILE << "\n";
    }
}
bool isUnique(const string& id) {
    ifstream file(DB_FILE.c_str());
    string line;
    getline(file, line);
    while (getline(file, line)) {
        string rowID = trim(line.substr(0, line.find(',')));
        if (rowID == trim(id)) { file.close(); return false; }
    }
    file.close();
    return true;
}
void appendRecord(const string& data) {
    ofstream file(DB_FILE.c_str(), ios::app);
    if (file.is_open()) {
        file << data << "\n";
        file.close();
        cout << "\n  [SUCCESS] New member added successfully.\n";
    } else {
        cerr << "[ERROR] Cannot open database for writing.\n";
    }
}
void searchByID(const string& id) {
    ifstream file(DB_FILE.c_str());
    string line;
    bool found = false;
    getline(file, line);
    while (getline(file, line)) {
        if (line.find(trim(id)) == 0) {
            printRecord(line);
            found = true;
            break;
        }
    }
    if (!found)
        cout << "\n  [NOT FOUND] No member with ID: " << id << "\n";
    file.close();
}
void updateRecord(const string& id, const string& newData) {
    ifstream in(DB_FILE.c_str());
    ofstream tmp(TEMP_FILE.c_str());
    string line;
    bool done = false;
    if (!in.is_open() || !tmp.is_open()) {
        cerr << "[ERROR] File access error.\n";
        return;
    }
    while (getline(in, line)) {
        string rowID = trim(line.substr(0, line.find(',')));
        if (rowID == trim(id)) {
            if (!newData.empty()) tmp << newData << "\n";
            done = true;
        } else {
            tmp << line << "\n";
        }
    }
    in.close();
    tmp.close();
    if (done) {
        remove(DB_FILE.c_str());
        rename(TEMP_FILE.c_str(), DB_FILE.c_str());
        if (newData.empty())
            cout << "\n  [DELETED] Member " << id << " removed from database.\n";
        else
            cout << "\n  [UPDATED] Member " << id << " updated successfully.\n";
    } else {
        remove(TEMP_FILE.c_str());
        cout << "\n  [NOT FOUND] Member ID: " << id << "\n";
    }
}
void listAll() {
    ifstream file(DB_FILE.c_str());
    string line;
    int count = 0;
    getline(file, line);
    cout << "\n";
    cout << left
         << setw(9)  << "ID"
         << setw(22) << "Full Name"
         << setw(11) << "Tier"
         << setw(12) << "Status"
         << "Phone" << "\n";
    cout << string(65, '-') << "\n";
    while (getline(file, line)) {
        vector<string> v = parseCSV(line);
        if (v.size() >= 9) {
            string name = v[1];
            if (name.length() > 19) name = name.substr(0, 19);
            cout << left
                 << setw(9)  << v[0]
                 << setw(22) << name
                 << setw(11) << v[2]
                 << setw(12) << v[5]
                 << v[7] << "\n";
            count++;
        }
    }
    cout << string(65, '-') << "\n";
    cout << "  Total members: " << count << "\n";
    file.close();
}
string collectMemberData(const string& id) {
    string name, tier, join, expiry, status, payment, phone, email;
    cout << "\n  Enter details for " << id << ":\n";
    cout << "  Full Name                           : "; getline(cin, name);
    cout << "  Tier (Basic / Gold / Premium)       : "; getline(cin, tier);
    cout << "  Join Date     (YYYY-MM-DD)          : "; getline(cin, join);
    cout << "  Expiry Date   (YYYY-MM-DD)          : "; getline(cin, expiry);
    cout << "  Status (Active/Expired/Suspended)   : "; getline(cin, status);
    cout << "  Payment  (Card / Cash / Online)     : "; getline(cin, payment);
    cout << "  Phone   (+XX-XXXXXXXXXX)            : "; getline(cin, phone);
    cout << "  Email                               : "; getline(cin, email);
    return id+","+name+","+tier+","+join+","+expiry+","+status+","+payment+","+phone+","+email;
}
int main() {
    initializeDatabase();
    HANDLE hSerial = openSerialPort(COM_PORT);
    if (hSerial == INVALID_HANDLE_VALUE) {
        cerr << "[WARN] ESP32 not found on " << COM_PORT << " - OFFLINE mode.\n";
        hSerial = INVALID_HANDLE_VALUE;
    } else {
        cout << "[INFO] ESP32 connected on " << COM_PORT << "\n";
        Sleep(2000);
        PurgeComm(hSerial, PURGE_RXCLEAR | PURGE_TXCLEAR);
    }
    int choice = 0;
    while (true) {
        cout << "\n";
        cout << "    FITNESS CLUB MEMBERSHIP MANAGER      \n";
        cout << "  1. Add New Member        (ESP32 key)   \n";
        cout << "  2. Search Member         (ESP32 key)   \n";
        cout << "  3. Update Member Record  (ESP32 key)   \n";
        cout << "  4. Delete Member Record  (ESP32 key)   \n";
        cout << "  5. List All Members      (no auth)     \n";
        cout << "  6. Exit                                \n";
        cout << "  Choice: ";        
        if (!(cin >> choice)) {
            cin.clear();
            cin.ignore(10000, '\n');
            cout << "  [ERROR] Please enter a valid number.\n";
            continue;
        }
        if (choice == 5) { listAll(); continue; }
        if (choice == 6) { cout << "\n  Goodbye!\n"; break; }
        if (choice < 1 || choice > 4) {
            cout << "  [ERROR] Enter a number from 1 to 6.\n";
            continue;
        }
        string id;
        if (hSerial != INVALID_HANDLE_VALUE) {
            cout << "\n  Press BOOT button on ESP32 to select Member ID...\n";
            cout << "  Then press Enter to send key: ";
            string dummy; 
            cin.ignore(); 
            getline(cin, dummy);
            cout << "  Sending SEND_KEY to ESP32...\n";
            id = getIDFromESP32(hSerial);
            if (id.empty()) {
                cout << "  [SKIPPED] No valid key received. Try again.\n";
                continue;
            }
        } else {
            cout << "  [OFFLINE] Enter Member ID (e.g. MEM042): ";
            cin >> id;
            id = trim(id);
            cin.ignore(); // Clean up newline for upcoming getline fields
        }
        if (choice == 1) {
            cout << "\n  --- ADD NEW MEMBER ---\n";
            if (!isUnique(id)) {
                cout << "  [DUPLICATE] " << id << " already exists in database.\n";
                cout << "  Press BOOT button on ESP32 to select a different ID.\n";
            } else {
                string record = collectMemberData(id);
                appendRecord(record);
                cout << "  Saved record:\n";
                searchByID(id);
            }
        }
        else if (choice == 2) {
            cout << "\n  --- SEARCH MEMBER ---\n";
            searchByID(id);
        }
        else if (choice == 3) {
            cout << "\n  --- UPDATE MEMBER ---\n";
            cout << "  Current record:\n";
            searchByID(id);
            if (!isUnique(id)) {
                string record = collectMemberData(id);
                updateRecord(id, record);
                cout << "  Updated record:\n";
                searchByID(id);
            } else {
                cout << "  [NOT FOUND] Cannot update. " << id << " does not exist.\n";
            }
        }
        else if (choice == 4) {
            cout << "\n  --- DELETE MEMBER ---\n";
            searchByID(id);
            if (!isUnique(id)) {
                cout << "\n  Are you sure you want to delete " << id << "? (y/n): ";
                char c; cin >> c;
                if (c == 'y' || c == 'Y') {
                    updateRecord(id, "");
                } else {
                    cout << "  [CANCELLED] Member was not deleted.\n";
                }
            } else {
                cout << "  [NOT FOUND] Cannot delete. " << id << " does not exist.\n";
            }
        }
    }
    if (hSerial != INVALID_HANDLE_VALUE) CloseHandle(hSerial);
    return 0;
}