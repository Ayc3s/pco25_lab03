#include "insurance.h"
#include "costs.h"
#include <pcosynchro/pcothread.h>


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


    moneyMutex.lock();
    money += INSURANCE_CONTRIBUTION;
    moneyMutex.unlock();
}

void Insurance::invoice(int bill, Seller* who) {
    stockMutex.lock();
    unpaidBills.emplace_back(who, bill);
    stockMutex.unlock();
}

void Insurance::payBills() {
    std::vector<std::pair<Seller*, int>> toPay;

    moneyMutex.lock();
    stockMutex.lock();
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
    stockMutex.unlock();
    moneyMutex.unlock();

    for (auto& [seller, amount] : toPay) {
        seller->pay(amount);
    }
}
