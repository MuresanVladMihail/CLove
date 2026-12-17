// Exercise the offline page script with just the controls it uses.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");

const gallery = path.resolve(__dirname, "../../docs/terrace");
const html = fs.readFileSync(path.join(gallery, "index.html"), "utf8");

function control() {
    return {
        addEventListener(event, callback) { this[event] = callback; },
        setAttribute(name, value) { this[name] = value; },
        style: { setProperty(name, value) { this[name] = value; } },
    };
}

for (const [, file] of html.matchAll(/(?:src|href)="([^"]+)"/g)) {
    assert.ok(fs.statSync(path.join(gallery, file)).isFile(), file);
}
const elements = new Map([...html.matchAll(/ id="(\w+)"/g)].map(([, id]) => [id, control()]));
const buttons = [...html.matchAll(/<button /g)].map(control);
const slider = control();
assert.match(html, /<input type="range"/);
assert.equal(buttons.length, 4);
const document = {
    getElementById: id => elements.get(id),
    querySelectorAll: selector => selector === "nav button" ? buttons : [],
    querySelector: selector => selector === "input" ? slider : null,
};
const script = html.match(/<script>([\s\S]+?)<\/script>/)[1];
vm.runInNewContext(script, { document }, { filename: "docs/terrace/index.html" });

for (const index of [0, 3, 1, 2, 0]) {
    buttons[index].click();
    const active = buttons.filter(button => button["aria-pressed"] === "true");
    assert.deepEqual(active, [buttons[index]]);
    for (const [image, link] of [["before", "original"], ["after", "study"]]) {
        const file = image + "-" + index + ".png";
        assert.equal(elements.get(image).src, file);
        assert.equal(elements.get(link).href, file);
    }
}
for (const value of ["0", "43", "100"]) {
    slider.value = value;
    slider.input();
    assert.equal(elements.get("frame").style["--split"], value + "%");
}
console.log("Terrace gallery controls and local links passed");
