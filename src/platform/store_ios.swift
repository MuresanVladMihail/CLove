/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
// love.store on iOS: StoreKit 2, which exists only in Swift (platform/ios/
// ios.cmake adds this file; store.h is its bridging header). The state and the
// events live in store.c; this file asks Apple and tells store.c the answers.

import Foundation
import StoreKit
import UIKit

// What was owned the last time Apple was asked, in a file, so that a player
// who paid is let in at once and without a network. Apple's own answer
// corrects it, but only a refund takes a product away: an empty answer may
// also mean that StoreKit has nothing to say yet.
private enum Memory {
    private static let lock = NSLock()

    private static var file: URL? {
        let folder = try? FileManager.default.url(
            for: .applicationSupportDirectory, in: .userDomainMask, appropriateFor: nil, create: true)
        return folder?.appendingPathComponent("clove-store-owned.json")
    }

    static func read() -> Set<String> {
        guard let file, let data = try? Data(contentsOf: file) else { return [] }
        return (try? JSONDecoder().decode(Set<String>.self, from: data)) ?? []
    }

    static func set(_ id: String, owned: Bool) {
        lock.lock()
        defer { lock.unlock() }
        var ids = read()
        guard ids.contains(id) != owned else { return }
        if owned { ids.insert(id) } else { ids.remove(id) }
        guard let file, let data = try? JSONEncoder().encode(ids) else { return }
        do {
            try data.write(to: file, options: .atomic)
        } catch {
            print("CLove store: could not remember what is owned: \(error)")
        }
    }
}

private func reason(for error: Error) -> store_Reason {
    switch error {
    case StoreKitError.networkError, is URLError:
        return STORE_REASON_NETWORK
    case StoreKitError.systemError(let cause) where cause is URLError:
        return STORE_REASON_NETWORK
    case Product.PurchaseError.purchaseNotAllowed:
        return STORE_REASON_NOT_ALLOWED
    case Product.PurchaseError.productUnavailable, StoreKitError.notAvailableInStorefront:
        return STORE_REASON_NO_PRODUCT
    default:
        return STORE_REASON_OTHER
    }
}

private func isCancel(_ error: Error) -> Bool {
    if case StoreKitError.userCancelled = error { return true }
    return false
}

// Apple's window belongs to the scene the game is in.
@MainActor private func confirmPurchase(of product: Product) async throws -> Product.PurchaseResult {
    if #available(iOS 17.0, *) {
        let scenes = UIApplication.shared.connectedScenes
        if let scene = scenes.first(where: { $0.activationState == .foregroundActive }) ?? scenes.first {
            return try await product.purchase(confirmIn: scene)
        }
    }
    return try await product.purchase()
}

private actor AppleStore {
    static let shared = AppleStore()

    private var products: [String: Product] = [:]
    private var known: Set<String> = []
    private var listener: Task<Void, Never>?

    func load(_ ids: [String]) async {
        known.formUnion(ids)
        listen()
        await refreshOwned()
        do {
            let found = try await Product.products(for: ids).filter { $0.type == .nonConsumable }
            for product in found {
                products[product.id] = product
                store_deliverProduct(product.id, product.displayName, product.description,
                                     product.displayPrice)
            }
            let missing = Set(ids).subtracting(found.map(\.id))
            if !missing.isEmpty {
                print("CLove store: no non-consumable product \(missing.sorted()) in the App Store")
            }
            // Not proof of a wrong id: StoreKit was seen to swallow a network
            // error here and answer with an empty list (iOS 26.2).
            if found.isEmpty {
                store_deliver(STORE_NO_PRODUCTS, nil, STORE_REASON_NO_PRODUCT)
            } else {
                store_deliver(STORE_PRODUCTS, nil, STORE_REASON_NONE)
            }
        } catch {
            print("CLove store: products: \(error)")
            store_deliver(STORE_NO_PRODUCTS, nil, reason(for: error))
        }
    }

    func buy(_ id: String) async {
        guard AppStore.canMakePayments else {
            return store_deliver(STORE_FAILED, id, STORE_REASON_NOT_ALLOWED)
        }
        guard let product = products[id] else {
            return store_deliver(STORE_FAILED, id, STORE_REASON_NO_PRODUCT)
        }
        do {
            switch try await confirmPurchase(of: product) {
            case .success(.verified(let transaction)):
                Memory.set(id, owned: true)
                await transaction.finish()
                store_deliver(STORE_PURCHASED, id, STORE_REASON_NONE)
            case .success(.unverified(_, let error)):
                print("CLove store: unverified purchase: \(error)")
                store_deliver(STORE_FAILED, id, STORE_REASON_UNVERIFIED)
            case .userCancelled:
                store_deliver(STORE_CANCELLED, id, STORE_REASON_NONE)
            case .pending:
                store_deliver(STORE_PENDING, id, STORE_REASON_NONE)
            @unknown default:
                store_deliver(STORE_FAILED, id, STORE_REASON_OTHER)
            }
        } catch {
            fail(id, error)
        }
    }

    // sync() may ask for the Apple Account's password, so only a tap calls it.
    func restore() async {
        do {
            try await AppStore.sync()
            await refreshOwned()
            store_deliver(STORE_RESTORED, nil, STORE_REASON_NONE)
        } catch {
            fail(nil, error)
        }
    }

    private func fail(_ id: String?, _ error: Error) {
        if isCancel(error) {
            store_deliver(STORE_CANCELLED, id, STORE_REASON_NONE)
        } else {
            print("CLove store: \(id ?? "restore"): \(error)")
            store_deliver(STORE_FAILED, id, reason(for: error))
        }
    }

    // Purchases made elsewhere: approved by a parent, on another device, a
    // code, a refund. Those from before this launch arrive here too.
    private func listen() {
        guard listener == nil else { return }
        listener = Task {
            for await result in Transaction.updates {
                await self.update(result)
            }
        }
    }

    private func update(_ result: VerificationResult<Transaction>) async {
        guard case .verified(let transaction) = result, transaction.productType == .nonConsumable
        else { return }
        let id = transaction.productID
        if transaction.revocationDate == nil {
            own(id, STORE_PURCHASED)
        } else if await !isEntitled(to: id, besides: transaction.id) {
            disown(id)
        }
        await transaction.finish()
    }

    private func isEntitled(to id: String, besides revoked: UInt64) async -> Bool {
        for await result in Transaction.currentEntitlements {
            if case .verified(let transaction) = result, transaction.productID == id,
               transaction.id != revoked {
                return true
            }
        }
        return false
    }

    private func refreshOwned() async {
        var entitled: Set<String> = []
        for await result in Transaction.currentEntitlements {
            if case .verified(let transaction) = result { entitled.insert(transaction.productID) }
        }
        for id in known {
            if entitled.contains(id) {
                own(id, STORE_RESTORED)
            } else if case .verified(let last)? = await Transaction.latest(for: id),
                      last.revocationDate != nil {
                disown(id)
            }
        }
    }

    private func own(_ id: String, _ kind: store_Kind) {
        Memory.set(id, owned: true)
        store_deliverOwned(id, true, kind)
    }

    private func disown(_ id: String) {
        Memory.set(id, owned: false)
        store_deliverOwned(id, false, STORE_REVOKED)
    }
}

// ---- called by store.c, on the main thread ----

@_cdecl("store_iosLoad")
func store_iosLoad(_ ids: UnsafePointer<UnsafePointer<CChar>?>, _ count: Int32) {
    let asked = (0..<Int(count)).compactMap { ids[$0].map { String(cString: $0) } }
    for id in Memory.read().intersection(asked) {
        store_deliverRemembered(id)
    }
    Task { await AppleStore.shared.load(asked) }
}

@_cdecl("store_iosBuy")
func store_iosBuy(_ id: UnsafePointer<CChar>) {
    let asked = String(cString: id)
    Task { await AppleStore.shared.buy(asked) }
}

@_cdecl("store_iosRestore")
func store_iosRestore() {
    Task { await AppleStore.shared.restore() }
}
