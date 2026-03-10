// Events.cpp : Этот файл содержит функцию "main". Здесь начинается и заканчивается выполнение программы.
//
#include <iostream>
#include <Windows.h>
#include <conio.h>

const int MAX_PLAYERS = 10;

// Глобальные флаги
volatile bool bossAlive = true;
volatile int alivePlayers = 0;
volatile int lastAttackerId = -1;

// Глобальные переменные-счётчики времени
volatile long bossTimeAttack = 0;
volatile long bossTimeSpecial = 0;
volatile long playerTimeAttack = 0;
volatile long playerTimeSpecial = 0;

// Критические секции
CRITICAL_SECTION g_cs;
CRITICAL_SECTION print_cs;
CRITICAL_SECTION time_cs;

// События
HANDLE hBattleEnd;
HANDLE hPlayerAttackEvent;

// Структуры
struct Bayum {
    long health = 9000000000;
    int resist = 44;
    int damage = 73843;
    int specialDamage = 150000;
    int attackCooldown = 5;
    int specialCooldown = 10;
};

struct Player {
    long health = 500000;
    int damage = 12000;
    int specialDamage = 30000;
    int attackCooldown = 2;
    int specialCooldown = 5;
    int defense = 20;
    int dodgeChance = 15;
    char name[64];
};

Bayum boss;
Player players[MAX_PLAYERS];
int num_players = 0;

// Дополнительные поля
long playerTotalDamage[MAX_PLAYERS] = { 0 };
bool playerAlive[MAX_PLAYERS] = { true };
bool playerHasAttacked[MAX_PLAYERS] = { false };  // кто уже атаковал в этом тике


// Логирование
void PrintLog(const char* msg) {
    EnterCriticalSection(&print_cs);
    std::cout << msg << std::endl;
    LeaveCriticalSection(&print_cs);
}

void PrintPlayerHP(int id) {
    EnterCriticalSection(&print_cs);
    if (playerAlive[id])
        std::cout << "[PLAYER] " << players[id].name << " HP: " << players[id].health << std::endl;
    else
        std::cout << "[PLAYER] " << players[id].name << " - DEAD" << std::endl;
    LeaveCriticalSection(&print_cs);
}

// Расчёт урона
double CalcDamageToBoss(int base) {
    return (base * (100 - boss.resist) / 100);
}

double CalcDamageToPlayer(int base, int defense) {
    return (base * (100 - defense) / 100);
}

// Атака игроков
void PlayerAttack(int id, bool special) {
    Player& p = players[id];
    if (!playerAlive[id] || !bossAlive) 
        return;

    int baseDmg = special ? p.specialDamage : p.damage;
    double effDmg = CalcDamageToBoss(baseDmg);

    EnterCriticalSection(&g_cs);
    if (!bossAlive || !playerAlive[id]) 
    { 
        LeaveCriticalSection(&g_cs); 
        return; 
    }

    boss.health -= effDmg;
    playerTotalDamage[id] += effDmg;
    lastAttackerId = id;

    if (boss.health <= 0) {
        boss.health = 0;
        bossAlive = false;
    }
    LeaveCriticalSection(&g_cs);

    EnterCriticalSection(&print_cs);
    if (special) {
        std::cout << "[ATTACK] " << p.name << " использует СПЕЦ-ПРИЁМ! Нанесено " << effDmg << " урона | Boss HP: " << boss.health << std::endl;
    }
    else {
        std::cout << "[ATTACK] " << p.name << " атакует Bayum. Нанесено " << effDmg << " урона | Boss HP: " << boss.health << std::endl;
    }
    LeaveCriticalSection(&print_cs);

    if (!bossAlive) {
        PrintLog("\n*** БОСС ПОБЕЖДЁН! ***");
        SetEvent(hBattleEnd);
    }
}

// Атака босса - одиночная 
void BossAttackSingle() {
    if (!bossAlive) 
        return;

    EnterCriticalSection(&g_cs);

    int targetId = -1;
    if (lastAttackerId >= 0 && lastAttackerId < num_players && playerAlive[lastAttackerId]) {
        targetId = lastAttackerId;
    }
    else {
        for (int i = 0; i < num_players; i++) {
            if (playerAlive[i]) {
                targetId = i;
                break;
            }
        }
    }

    if (targetId == -1) 
    { 
        LeaveCriticalSection(&g_cs); 
        return; 
    }

    Player& target = players[targetId];

    if (rand() % 100 < target.dodgeChance) {
        LeaveCriticalSection(&g_cs);
        EnterCriticalSection(&print_cs);
        std::cout << "[DODGE] " << target.name << " уклонился от атаки Bayum!" << std::endl;
        LeaveCriticalSection(&print_cs);
        return;
    }

    double dmg = CalcDamageToPlayer(boss.damage, target.defense);
    target.health -= dmg;
    if (target.health <= 0) {
        target.health = 0;
        playerAlive[targetId] = false;
        alivePlayers--;
    }
    LeaveCriticalSection(&g_cs);

    EnterCriticalSection(&print_cs);
    std::cout << "[BOSS ATK] Bayum атакует " << target.name << " на " << dmg
        << " | " << target.name << " HP: " << target.health;
    if (!playerAlive[targetId]) 
        std::cout << " ***ПОГИБ***";
    std::cout << std::endl;
    LeaveCriticalSection(&print_cs);

    if (alivePlayers <= 0) {
        PrintLog("\n*** ВСЕ ИГРОКИ ПОГИБЛИ! ПОБЕДА БОССА! ***");
        SetEvent(hBattleEnd);
    }
}

//  Атака босса - массовая
void BossAttackSpecial() {
    if (!bossAlive) 
        return;

    double mult = 1.0 - 0.05 * (num_players - 1);
    int baseDmg = (boss.specialDamage * mult);

    EnterCriticalSection(&print_cs);
    std::cout << "\n[BOSS SPECIAL ATK] *** Bayum использует МАССОВУЮ АТАКУ! *** (урон: " << baseDmg << ")\n" << std::endl;
    LeaveCriticalSection(&print_cs);

    EnterCriticalSection(&g_cs);
    for (int i = 0; i < num_players; i++) {
        if (!playerAlive[i]) 
            continue;
        Player& p = players[i];

        if (rand() % 100 < p.dodgeChance) {
            LeaveCriticalSection(&g_cs);
            EnterCriticalSection(&print_cs);
            std::cout << "[DODGE] " << p.name << " уклонился от массовой атаки!" << std::endl;
            LeaveCriticalSection(&print_cs);
            EnterCriticalSection(&g_cs);
            continue;
        }

        double dmg = CalcDamageToPlayer(baseDmg, p.defense);
        p.health -= dmg;
        if (p.health <= 0) {
            p.health = 0;
            playerAlive[i] = false;
            alivePlayers--;
        }

        EnterCriticalSection(&print_cs);
        std::cout << "[BOSS SPECIAL ATK] " << p.name << " на " << dmg
            << " | " << p.name << " HP: " << p.health;
        if (!playerAlive[i]) std::cout << " ***ПОГИБ***";
        std::cout << std::endl;
        LeaveCriticalSection(&print_cs);
    }

    if (alivePlayers <= 0) {
        PrintLog("\n*** ВСЕ ИГРОКИ ПОГИБЛИ! ПОБЕДА БОССА! ***");
        SetEvent(hBattleEnd);
    }
    LeaveCriticalSection(&g_cs);
}

// Поток игроков
DWORD WINAPI PlayerThread(LPVOID) {
    while (bossAlive && alivePlayers > 0) {
        if (WaitForSingleObject(hBattleEnd, 0) == WAIT_OBJECT_0) 
            break;

            EnterCriticalSection(&time_cs);
            int curAttack = playerTimeAttack;
            int curSpecial = playerTimeSpecial;
            LeaveCriticalSection(&time_cs);

            bool anyoneAttacked = false;
            bool specialAvailable = (curSpecial >= 5);

            // Каждый живой игрок атакует по очереди и спим 0.1 секунду
            for (int i = 0; i < num_players; i++) {
                if (!bossAlive || !playerAlive[i]) 
                    continue;
                Player& p = players[i];
                bool willAttack = false;
                bool isSpecial = false;
                if (WaitForSingleObject(hPlayerAttackEvent, 0) == WAIT_OBJECT_0) {
                    EnterCriticalSection(&print_cs);
                    for (int i = 0; i < num_players; i++)
                        PrintPlayerHP(i);
                    LeaveCriticalSection(&print_cs);
                }

                if (specialAvailable && curSpecial >= p.specialCooldown) {
                    willAttack = true;
                    isSpecial = true;
                }
                else if (curAttack >= p.attackCooldown) {
                    willAttack = true;
                    isSpecial = false;
                }

                if (willAttack) {
                    PlayerAttack(i, isSpecial);
                    playerHasAttacked[i] = true;
                    anyoneAttacked = true;
                    Sleep(100);

                    if (!bossAlive) break;
                }
            }

            if (anyoneAttacked) {
                EnterCriticalSection(&time_cs);
                if (specialAvailable) {
                    playerTimeSpecial = 0;
                    for (int i = 0; i < num_players; i++) playerHasAttacked[i] = false;
                }
                else {
                    playerTimeAttack = 0;
                    for (int i = 0; i < num_players; i++) playerHasAttacked[i] = false;
                }
                LeaveCriticalSection(&time_cs);
            }
        
        Sleep(10);
    }
    return 0;
}

// Поток босса
DWORD WINAPI BossThread(LPVOID) {
    while (bossAlive && alivePlayers > 0) {
        if (WaitForSingleObject(hBattleEnd, 0) == WAIT_OBJECT_0) 
            break;

            EnterCriticalSection(&time_cs);
            int curAttack = bossTimeAttack;
            int curSpecial = bossTimeSpecial;
            LeaveCriticalSection(&time_cs);

            if (curSpecial >= boss.specialCooldown) {
                BossAttackSpecial();
                EnterCriticalSection(&time_cs);
                PulseEvent(hPlayerAttackEvent);
                bossTimeSpecial = 0;
                LeaveCriticalSection(&time_cs);
            }
            else if (curAttack >= boss.attackCooldown) {
                BossAttackSingle();
                EnterCriticalSection(&time_cs);
                bossTimeAttack = 0;
                LeaveCriticalSection(&time_cs);
            }
        Sleep(10);
    }
    return 0;
}

// Поток таймера
DWORD WINAPI TimerThread(LPVOID) {
    while (bossAlive && alivePlayers > 0) {
        if (WaitForSingleObject(hBattleEnd, 1000) == WAIT_OBJECT_0) 
            break;

        Sleep(1000);

        EnterCriticalSection(&time_cs);
        bossTimeAttack++;
        bossTimeSpecial++;
        playerTimeAttack++;
        playerTimeSpecial++;

        LeaveCriticalSection(&time_cs);
    }
    return 0;
}

// Статистика
void PrintFinalStats() {
    PrintLog("\n=== СТАТИСТИКА БОЯ ===");

    int sortedIdx[MAX_PLAYERS];
    for (int i = 0; i < num_players; i++) 
        sortedIdx[i] = i;

    for (int i = 0; i < num_players - 1; i++) {
        for (int j = 0; j < num_players - i - 1; j++) {
            if (playerTotalDamage[sortedIdx[j]] < playerTotalDamage[sortedIdx[j + 1]]) {
                int tmp = sortedIdx[j];
                sortedIdx[j] = sortedIdx[j + 1];
                sortedIdx[j + 1] = tmp;
            }
        }
    }

    PrintLog("\nТоп-3 игрока по урону:");
    int limit = (num_players < 3) ? num_players : 3;
    for (int i = 0; i < limit; i++) {
        int idx = sortedIdx[i];
        EnterCriticalSection(&print_cs);
        std::cout << (i + 1) << ". " << players[idx].name << " - " << playerTotalDamage[idx] << " урона" << std::endl;
        LeaveCriticalSection(&print_cs);
    }
}

int main() {
    setlocale(0, "rus");
    srand(GetTickCount64());

    InitializeCriticalSection(&g_cs);
    InitializeCriticalSection(&print_cs);
    InitializeCriticalSection(&time_cs);

    hBattleEnd = CreateEvent(NULL, TRUE, FALSE, NULL);
    hPlayerAttackEvent = CreateEvent(NULL, FALSE, FALSE, NULL);

    int num = 0;
    while (num < 1 || num > 10) {
        std::cout << "Сколько игроков участвует в рейде? (1-10): ";
        std::cin >> num;
    }
    num_players = num;

    for (int i = 0; i < num; i++) {
        std::cout << "Введите имя игрока №" << (i + 1) << ": ";
        std::cin >> players[i].name;
        playerAlive[i] = true;
        players[i].health = 500000;
        players[i].damage = 10000 + rand() % 10000;
        players[i].specialDamage = (players[i].damage * 2.5);
        playerTotalDamage[i] = 0;
        playerHasAttacked[i] = false;
    }

    alivePlayers = num;
    boss.health = 1000000;
    bossAlive = true;
    lastAttackerId = -1;

    bossTimeAttack = 0;
    bossTimeSpecial = 0;
    playerTimeAttack = 0;
    playerTimeSpecial = 0;

    std::cout << "\n=== НАЧАЛО РЕЙДА НА BAYUM ===\n";
    std::cout << "[BOSS] Bayum HP: " << boss.health << std::endl;
    for (int i = 0; i < num; i++) 
        PrintPlayerHP(i);

    std::cout << "\nНажмите любую клавишу для старта битвы...\n";
    _getch();

    HANDLE hPlayerThread = CreateThread(NULL, 0, PlayerThread, NULL, 0, NULL);
    HANDLE hBossThread = CreateThread(NULL, 0, BossThread, NULL, 0, NULL);
    HANDLE hTimerThread = CreateThread(NULL, 0, TimerThread, NULL, 0, NULL);

    WaitForSingleObject(hBattleEnd, INFINITE);

    WaitForSingleObject(hPlayerThread, 2000);
    WaitForSingleObject(hBossThread, 2000);
    WaitForSingleObject(hTimerThread, 2000);

    if (!bossAlive && alivePlayers > 0)
        PrintLog("\n*** ПОБЕДА КОМАНДЫ! ***");
    else
        PrintLog("\n*** ПОБЕДА БОССА! ***");

    PrintFinalStats();

    CloseHandle(hPlayerThread);
    CloseHandle(hBossThread);
    CloseHandle(hTimerThread);
    CloseHandle(hBattleEnd);
    CloseHandle(hPlayerAttackEvent);
    DeleteCriticalSection(&g_cs);
    DeleteCriticalSection(&print_cs);
    DeleteCriticalSection(&time_cs);

    return 0;
}

// Запуск программы: CTRL+F5 или меню "Отладка" > "Запуск без отладки"
// Отладка программы: F5 или меню "Отладка" > "Запустить отладку"

// Советы по началу работы 
//   1. В окне обозревателя решений можно добавлять файлы и управлять ими.
//   2. В окне Team Explorer можно подключиться к системе управления версиями.
//   3. В окне "Выходные данные" можно просматривать выходные данные сборки и другие сообщения.
//   4. В окне "Список ошибок" можно просматривать ошибки.
//   5. Последовательно выберите пункты меню "Проект" > "Добавить новый элемент", чтобы создать файлы кода, или "Проект" > "Добавить существующий элемент", чтобы добавить в проект существующие файлы кода.
//   6. Чтобы снова открыть этот проект позже, выберите пункты меню "Файл" > "Открыть" > "Проект" и выберите SLN-файл.
