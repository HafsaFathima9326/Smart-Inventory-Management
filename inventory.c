#include <stdio.h>
#include <string.h>
#include <winsock2.h>

#pragma comment(lib, "ws2_32.lib")

#define PORT 8080
#define MAX 100

struct Item {
    int id;
    char name[30];
    int qty;
    float price;
    int rack;
    int row;
    int col;
};

/* 1. ARRAY: stores all products */
struct Item items[MAX];
int total = 0;

/* 2. STACK: stores last changed product ID (LIFO) */
int stack[MAX];
int top = -1;

/* 3. QUEUE: stores recent action names (FIFO) */
char queue[MAX][20];
int front = 0;
int rear = 0;
int q_total = 0;

/* Push ID onto top of stack */
void push(int id) {
    if (top < MAX - 1) {
        top = top + 1;
        stack[top] = id;
    }
}

/* Add action to back of queue */
void enqueue(char action[]) {
    if (q_total < MAX) {
        strcpy(queue[rear], action);
        rear = (rear + 1) % MAX;
        q_total = q_total + 1;
    }
}

/* Save products from array to products.txt */
void save_products() {
    FILE *f = fopen("products.txt", "w");
    if (f == NULL) {
        return;
    }

    for (int i = 0; i < total; i++) {
        fprintf(f, "%d %s %d %.2f %d %d %d\n",
                items[i].id, items[i].name, items[i].qty, items[i].price,
                items[i].rack, items[i].row, items[i].col);
    }
    fclose(f);
}

/* Load products from products.txt into array */
void load_products() {
    FILE *f = fopen("products.txt", "r");
    if (f == NULL) {
        return;
    }

    total = 0;
    while (total < MAX) {
        int ok = fscanf(f, "%d %29s %d %f %d %d %d",
                        &items[total].id, items[total].name,
                        &items[total].qty, &items[total].price,
                        &items[total].rack, &items[total].row,
                        &items[total].col);
        if (ok != 7) {
            break;
        }
        total = total + 1;
    }
    fclose(f);
}

/* 4. SEARCHING: linear search for a product by ID */
int search_id(int id) {
    for (int i = 0; i < total; i++) {
        if (items[i].id == id) {
            return i;
        }
    }
    return -1;
}

/* Send HTTP response header and body */
void send_response(SOCKET client, char content_type[], char body[]) {
    char header[256];
    sprintf(header,
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: %s\r\n"
            "Content-Length: %d\r\n"
            "Connection: close\r\n\r\n",
            content_type, (int)strlen(body));

    send(client, header, (int)strlen(header), 0);
    send(client, body, (int)strlen(body), 0);
}

/* Read a file (like index.html or style.css) and send it */
void send_file(SOCKET client, char filename[], char content_type[]) {
    FILE *f = fopen(filename, "r");
    if (f == NULL) {
        send_response(client, content_type, "");
        return;
    }

    static char buffer[32768];
    int n = (int)fread(buffer, 1, sizeof(buffer) - 1, f);
    buffer[n] = '\0';
    fclose(f);

    send_response(client, content_type, buffer);
}

/* Send product list as plain lines for index.html to display */
void send_items(SOCKET client, int filter_id) {
    static char all_text[16384];
    char line[200];
    all_text[0] = '\0';

    for (int i = 0; i < total; i++) {
        if (filter_id != -1 && items[i].id != filter_id) {
            continue;
        }
        sprintf(line, "%d|%s|%d|%.2f|%d|%d|%d\n",
                items[i].id, items[i].name, items[i].qty, items[i].price,
                items[i].rack, items[i].row, items[i].col);
        strcat(all_text, line);
    }

    send_response(client, "text/plain", all_text);
}

int main() {
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        printf("Winsock failed\n");
        return 1;
    }

    load_products();

    SOCKET server = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);
    addr.sin_addr.s_addr = INADDR_ANY;

    if (server == INVALID_SOCKET ||
        bind(server, (struct sockaddr *)&addr, sizeof(addr)) == SOCKET_ERROR ||
        listen(server, 5) == SOCKET_ERROR) {
        printf("Could not start server on port %d\n", PORT);
        return 1;
    }

    printf("Open http://localhost:%d\n", PORT);

    while (1) {
        SOCKET client = accept(server, NULL, NULL);
        if (client == INVALID_SOCKET) {
            continue;
        }

        char req[2048] = "";
        int got = recv(client, req, sizeof(req) - 1, 0);
        if (got > 0) {
            req[got] = '\0';

            if (strncmp(req, "GET /style.css", 14) == 0) {
                send_file(client, "style.css", "text/css");
                closesocket(client);
                continue;
            }

            int filter_id = -1;
            int id, qty, rack, row, col;
            float price;
            char name[30];
            char *qmark = strchr(req, '?');

            /* ADD product */
            if (qmark != NULL && strncmp(req, "GET /add?", 9) == 0) {
                int count_read = sscanf(qmark + 1,
                                        "id=%d&name=%29[^&]&q=%d&price=%f&rack=%d&row=%d&col=%d",
                                        &id, name, &qty, &price, &rack, &row, &col);
                if (count_read == 7 && total < MAX && search_id(id) == -1) {
                    for (int i = 0; name[i] != '\0'; i++) {
                        if (name[i] == '+' || name[i] == ' ') {
                            name[i] = '_';
                        }
                    }
                    items[total].id = id;
                    strcpy(items[total].name, name);
                    items[total].qty = qty;
                    items[total].price = price;
                    items[total].rack = rack;
                    items[total].row = row;
                    items[total].col = col;
                    total = total + 1;

                    push(id);
                    enqueue("ADD");
                    save_products();
                }
                send_file(client, "index.html", "text/html");
            }
            /* DELETE product */
            else if (qmark != NULL && strncmp(req, "GET /delete?", 12) == 0) {
                if (sscanf(qmark + 1, "id=%d", &id) == 1) {
                    int pos = search_id(id);
                    if (pos != -1) {
                        push(id);
                        for (int i = pos; i < total - 1; i++) {
                            items[i] = items[i + 1];
                        }
                        total = total - 1;
                        enqueue("DELETE");
                        save_products();
                    }
                }
                send_file(client, "index.html", "text/html");
            }
            /* UPDATE product */
            else if (qmark != NULL && strncmp(req, "GET /update?", 12) == 0) {
                int count_read = sscanf(qmark + 1,
                                        "id=%d&q=%d&price=%f&rack=%d&row=%d&col=%d",
                                        &id, &qty, &price, &rack, &row, &col);
                if (count_read == 6) {
                    int pos = search_id(id);
                    if (pos != -1) {
                        items[pos].qty = qty;
                        items[pos].price = price;
                        items[pos].rack = rack;
                        items[pos].row = row;
                        items[pos].col = col;
                        push(id);
                        enqueue("UPDATE");
                        save_products();
                    }
                }
                send_file(client, "index.html", "text/html");
            }
            /* SEARCH / DISPLAY items */
            else if (strncmp(req, "GET /api/items", 14) == 0) {
                if (qmark != NULL) {
                    sscanf(qmark + 1, "id=%d", &filter_id);
                }
                send_items(client, filter_id);
            }
            /* OPEN main page */
            else {
                send_file(client, "index.html", "text/html");
            }
        }

        closesocket(client);
    }

    return 0;
}