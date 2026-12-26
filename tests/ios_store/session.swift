/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
// Apple's local test store (StoreKitTest) for tests/ios_store/run.sh: brings
// it into the state CLOVE_STORE_SESSION names before the engine starts, and
// afterwards plays the parent who approves and the refund. The modes are the
// pretend store's (src/platform/store_pretend.h).

import Foundation
import StoreKit
import StoreKitTest

private let unlock = "org.clove.test.unlock"
private var session: SKTestSession?
private let later: TimeInterval = 2

@available(iOS 17.0, *)
private func prepare(_ mode: String, _ session: SKTestSession) async throws {
    session.disableDialogs = true
    if mode == "again" { return }
    session.resetToDefaultState()
    session.disableDialogs = true
    session.clearTransactions()
    switch mode {
    case "owned":
        try await session.buyProduct(identifier: unlock)
    case "pending":
        session.askToBuyEnabled = true
    case "cancel":
        try await session.setSimulatedError(.generic(.userCancelled), forAPI: .purchase)
    case "fail":
        try await session.setSimulatedError(.generic(.unknown), forAPI: .purchase)
        try await session.setSimulatedError(.generic(.unknown), forAPI: .appStoreSync)
    case "offline":
        let gone = URLError(.notConnectedToInternet)
        try await session.setSimulatedError(.generic(.networkError(gone)), forAPI: .loadProducts)
        try await session.setSimulatedError(.generic(.networkError(gone)), forAPI: .appStoreSync)
    default:
        break
    }
}

// Waits for the game's purchase to show up, then answers it.
private func answerLater(_ mode: String, _ session: SKTestSession) {
    guard mode == "pending" || mode == "refund" else { return }
    Thread.detachNewThread {
        while true {
            Thread.sleep(forTimeInterval: 0.2)
            guard let made = session.allTransactions().first else { continue }
            Thread.sleep(forTimeInterval: later)
            do {
                if mode == "pending" {
                    try session.approveAskToBuyTransaction(identifier: made.identifier)
                } else {
                    try session.refundTransaction(identifier: made.identifier)
                }
                print("SESSION \(mode) answered")
            } catch {
                print("SESSION \(mode): \(error)")
            }
            return
        }
    }
}

@_cdecl("store_test_begin")
func store_test_begin() {
    setvbuf(stdout, nil, _IOLBF, 0)
    guard let mode = ProcessInfo.processInfo.environment["CLOVE_STORE_SESSION"] else { return }
    guard #available(iOS 17.0, *) else { return print("SESSION needs a simulator with iOS 17") }
    let file = Bundle.main.bundleURL.appendingPathComponent("game/Unlock.storekit")
    do {
        let made = try SKTestSession(contentsOf: file)
        session = made
        let ready = DispatchSemaphore(value: 0)
        Task.detached {
            do {
                try await prepare(mode, made)
                print("SESSION \(mode) ready")
            } catch {
                print("SESSION \(mode): \(error)")
            }
            ready.signal()
        }
        if ready.wait(timeout: .now() + 20) == .timedOut { print("SESSION \(mode): timed out") }
        answerLater(mode, made)
    } catch {
        print("SESSION no test store: \(error)")
    }
}
