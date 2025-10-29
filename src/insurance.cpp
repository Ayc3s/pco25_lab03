#include "insurance.h"
#include "costs.h"
#include <pcosynchro/pcothread.h>

static PcoMutex mutex;

Insurance::Insurance(int uniqueId, int fund) : Seller(fund, uniqueId) {}

void Insurance::run() {
    logger() << "Insurance " <<  uniqueId << " starting with fund " << money << std::endl;

    while (true) {
        clock->worker_wait_day_start();
        if (PcoThread::thisThread()->stopRequested()) break;

        // Réception de la somme des cotisations journalières des assurés
        receiveContributions();

        // Payer les factures
        payBills();

        clock->worker_end_day();
    }

    logger() << "Insurance " <<  uniqueId << " stopping with fund " << money << std::endl;
}

void Insurance::receiveContributions() {

    mutex.lock();
    money += INSURANCE_CONTRIBUTION;
    mutex.unlock();
}

void Insurance::invoice(int bill, Seller* who) {
    mutex.lock();
    unpaidBills.emplace_back(who, bill);
    mutex.unlock();
}

void Insurance::payBills() {
    std::vector<std::pair<Seller*, int>> toPay;

    mutex.lock();
    for (auto& [seller, amount] : unpaidBills) {
        if (money >= amount) {
            money -= amount;
            toPay.emplace_back(seller, amount);
            amount = -1;
        }
    }
    unpaidBills.erase(std::remove_if(unpaidBills.begin(), unpaidBills.end(),
                                     [](const auto& p){ return p.second < 0; }),
                      unpaidBills.end());
    mutex.unlock();

    for (auto& [seller, amount] : toPay) {
        seller->pay(amount);
    }
}
