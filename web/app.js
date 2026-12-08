// Warehouse web UI. Every change it makes runs one of the project's console commands on the
// server (order, fulfill, ship, deliver, cancel, stock, remove, product, report; see
// include/WebApi.h). This file checks nothing itself: what you type is sent as is, and the
// command's own reply is what you see.
"use strict";

const STATUSES = ["backordered", "pending", "fulfilled", "shipped", "delivered", "cancelled"];
const ACTION_LABELS = { confirm: "Confirm", fulfill: "Fulfill", ship: "Ship", deliver: "Mark delivered", cancel: "Cancel" };
const POLL_MS = 4000;

const ui = {
  data: null,          // last state from the server
  dataKey: "",         // its JSON text, to skip redraws when nothing changed
  orderFilter: "all",
  report: "summary",
  history: [],
  historyIndex: 0,
  productMode: "new",
};

const $ = (id) => document.getElementById(id);

// Builds an element. Text is always set as text, never parsed as HTML.
function h(tag, props = {}, ...children) {
  const el = document.createElement(tag);
  for (const [key, value] of Object.entries(props)) {
    if (value === undefined || value === null || value === false) continue;
    if (key === "class") el.className = value;
    else if (key === "text") el.textContent = value;
    else if (key.startsWith("on")) el.addEventListener(key.slice(2), value);
    else if (key === "dataset") Object.assign(el.dataset, value);
    else el.setAttribute(key, value === true ? "" : value);
  }
  for (const child of children.flat()) {
    if (child === null || child === undefined || child === false) continue;
    el.append(child instanceof Node ? child : document.createTextNode(String(child)));
  }
  return el;
}

const fmtInt = (n) => Number(n).toLocaleString();
const fmtPrice = (n) => Number(n).toLocaleString(undefined, { minimumFractionDigits: 2, maximumFractionDigits: 2 });
const linesText = (lines) => lines.map((l) => `${l.sku} ×${l.quantity}`).join(", ");

// ---------------------------------------------------------------- server calls

async function api(method, path, body) {
  let response;
  try {
    response = await fetch(path, {
      method,
      headers: body === undefined ? {} : { "Content-Type": "application/json" },
      body: body === undefined ? undefined : JSON.stringify(body),
    });
  } catch {
    setStorage("down");
    return { ok: false, message: "Can't reach the warehouse server. Is warehouse_web running?" };
  }
  let json;
  try {
    json = await response.json();
  } catch {
    json = { ok: false, message: `Unexpected reply from the server (${response.status}).` };
  }
  if (json.storage) setStorage(json.storage);
  if (json.state) applyState(json.state);
  return json;
}

// Sends a change, shows its message, and returns the reply.
async function act(method, path, body) {
  const result = await api(method, path, body);
  // A backordered order was created (ok), but someone has to act on it.
  if (result.message) toast(result.message, result.orderStatus === "backordered" ? "warn" : result.ok);
  return result;
}

async function refresh() {
  await api("GET", "/api/state");
}

function setStorage(kind) {
  const el = $("storage");
  el.className = "storage " + (kind === "postgresql" ? "ok" : kind === "memory" ? "memory" : "down");
  el.textContent = kind === "postgresql" ? "Saved to PostgreSQL"
    : kind === "memory" ? "In memory: not saved"
    : "Server unreachable";
}

function applyState(state) {
  const key = JSON.stringify(state);
  const changedSkus = new Set();
  if (ui.data) {
    const before = new Map(ui.data.products.map((p) => [p.sku, p.available]));
    for (const p of state.products) if (before.has(p.sku) && before.get(p.sku) !== p.available) changedSkus.add(p.sku);
  }
  if (key === ui.dataKey) return;
  ui.data = state;
  ui.dataKey = key;
  render(changedSkus);
}

// ---------------------------------------------------------------- toasts & confirm

// `tone`: true (worked), false (refused), or "warn" (worked, but needs attention).
function toast(message, tone = true) {
  const kind = tone === "warn" ? " warn" : tone ? "" : " bad";
  const el = h("div", { class: "toast" + kind, role: tone === true ? "status" : "alert", text: message });
  $("toasts").append(el);
  setTimeout(() => el.remove(), tone === true ? 4000 : 7000);
}

function confirmAction(title, body, okLabel) {
  const dialog = $("confirm-dialog");
  $("confirm-title").textContent = title;
  $("confirm-body").textContent = body;
  $("confirm-ok").textContent = okLabel;
  dialog.returnValue = "";
  dialog.showModal();
  return new Promise((resolve) => {
    dialog.addEventListener("close", () => resolve(dialog.returnValue === "ok"), { once: true });
  });
}

// ---------------------------------------------------------------- navigation

const VIEWS = ["overview", "orders", "inventory", "products", "reports", "console"];

function showView() {
  const name = VIEWS.includes(location.hash.slice(1)) ? location.hash.slice(1) : "overview";
  for (const view of VIEWS) $("view-" + view).hidden = view !== name;
  for (const link of document.querySelectorAll("nav a")) {
    if (link.dataset.view === name) link.setAttribute("aria-current", "page");
    else link.removeAttribute("aria-current");
  }
  if (name === "reports") loadReport(ui.report);
  if (name === "console") $("console-line").focus();
}

// ---------------------------------------------------------------- rendering

function render(changedSkus = new Set()) {
  const d = ui.data;
  if (!d) return;
  const by = d.summary.byStatus;

  $("nav-pending").textContent = by.pending || "";
  $("nav-low").textContent = d.summary.lowStock || "";

  renderOverview(d);
  renderOrders(d);
  renderInventory(d, changedSkus);
  renderProducts(d);
  refreshLineOptions();
}

function renderOverview(d) {
  const by = d.summary.byStatus;
  $("kpi-pending").textContent = fmtInt(by.pending);
  $("kpi-fulfilled").textContent = fmtInt(by.fulfilled);
  $("kpi-units").textContent = fmtInt(d.summary.unitsAvailable);
  $("kpi-low").textContent = fmtInt(d.summary.lowStock);
  $("kpi-low").parentElement.classList.toggle("alert", d.summary.lowStock > 0);

  renderShelf(d);

  // Orders by status, in lifecycle order. Pending is the work to do, so it alone is accented.
  const total = d.summary.orders;
  $("status-total").textContent = `${fmtInt(total)} total`;
  $("status-list").replaceChildren(...STATUSES.map((s) =>
    h("li", { class: s === "pending" && by.pending > 0 ? "lead" : "" },
      h("span", { class: "status-name", text: cap(s) }),
      h("span", { class: "status-count", text: fmtInt(by[s]) }),
      h("span", { class: "status-track", "aria-hidden": "true" },
        h("span", { style: `transform:scaleX(${total ? by[s] / total : 0})` })))));

  // Backorders whose stock has come in (oldest first) go ahead of the pending orders.
  const fillable = new Set(d.summary.fillableBackorders);
  const ready = d.orders.filter((o) => fillable.has(o.id))
    .map((o) => [o, "confirm", "Confirm", `Backordered · stock is in · ${linesText(o.lines)}`]);
  const pending = d.orders.filter((o) => o.status === "pending")
    .map((o) => [o, "fulfill", "Fulfill", linesText(o.lines)]);
  const next = [...ready, ...pending].slice(0, 6);
  $("overview-pending").replaceChildren(next.length === 0
    ? h("p", { class: "muted", text: "Nothing waiting. New orders show up here." })
    : h("ul", { class: "mini-list" }, next.map(([o, action, label, meta]) =>
        h("li", {},
          h("div", {}, h("strong", { text: `#${o.id} ` }), o.customerId,
            h("div", { class: "meta", text: meta })),
          h("button", { class: "btn small", onclick: () => orderAction(o, action), text: label })))));

  const low = d.products.filter((p) => p.lowStock);
  $("overview-low").replaceChildren(low.length === 0
    ? h("p", { class: "muted", text: "Every active product is above its reorder point." })
    : h("ul", { class: "mini-list" }, low.map((p) =>
        h("li", {},
          h("div", {}, h("span", { class: "sku", text: p.sku }), " ", p.name,
            h("div", { class: "meta", text: `${fmtInt(p.available)} left · reorder at ${fmtInt(p.reorderThreshold)}` })),
          h("button", { class: "btn small", onclick: () => focusAdjust(p.sku), text: "Add stock" })))));
}

// Each active product's available units against its reorder point. The reorder point is a
// strip of floor tape; bars at or below it turn amber.
function renderShelf(d) {
  const products = d.products.filter((p) => p.active);
  const scale = Math.max(1, ...products.map((p) => Math.max(p.available, p.reorderThreshold))) * 1.08;
  const pct = (n) => `${(n / scale) * 100}%`;

  $("shelf").replaceChildren(...(products.length === 0
    ? [h("li", { class: "muted", text: "No active products yet." })]
    : products.map((p) => h("li", {
        class: "shelf-row" + (p.lowStock ? " low" : ""),
        role: "img",
        "aria-label": `${p.sku} ${p.name}: ${p.available} available, reorder at ${p.reorderThreshold}${p.lowStock ? ", low" : ""}`,
      },
        h("span", { class: "shelf-label" },
          h("span", { class: "sku", text: p.sku }),
          h("span", { class: "shelf-name", text: p.name })),
        h("span", { class: "shelf-track" },
          h("span", { class: "shelf-bar", style: `width:${pct(p.available)}` }),
          p.reorderThreshold > 0
            ? h("span", { class: "tape", style: `left:${pct(p.reorderThreshold)}`, title: `Reorder at ${fmtInt(p.reorderThreshold)}` })
            : null),
        h("span", { class: "shelf-count", text: fmtInt(p.available) })))));
}

function renderOrders(d) {
  const by = d.summary.byStatus;
  const filters = [["all", "All", d.summary.orders], ...STATUSES.map((s) => [s, cap(s), by[s]])];
  $("order-filters").replaceChildren(...filters.map(([key, label, n]) =>
    h("button", {
      class: "chip", "aria-pressed": String(ui.orderFilter === key),
      onclick: () => { ui.orderFilter = key; renderOrders(ui.data); },
    }, label, " ", h("span", { class: "n", text: n }))));

  const query = $("order-search").value.trim().toLowerCase();
  const rows = d.orders
    .filter((o) => ui.orderFilter === "all" || o.status === ui.orderFilter)
    .filter((o) => !query || o.customerId.toLowerCase().includes(query) || String(o.id) === query.replace("#", ""))
    .slice().reverse();  // newest first

  $("orders-body").replaceChildren(...(rows.length === 0
    ? [h("tr", {}, h("td", { class: "empty", colspan: 5,
        text: d.orders.length === 0 ? "No orders yet. Create one above." : "No orders match." }))]
    : rows.map((o) => h("tr", {},
        h("td", { class: "num", text: o.id }),
        h("td", { text: o.customerId }),
        h("td", { class: "sku", text: linesText(o.lines) }),
        h("td", {}, h("span", { class: `pill ${o.status}`, text: o.status })),
        h("td", { class: "actions-col" }, o.actions.length === 0
          ? h("span", { class: "muted", text: "Done" })
          : o.actions.map((a) => h("button", {
              class: a === "cancel" ? "btn small link" : "btn small",
              onclick: () => orderAction(o, a), text: ACTION_LABELS[a],
            })))))));
}

function renderInventory(d, changedSkus) {
  // Keep anything typed into the adjust boxes across redraws.
  const typed = new Map();
  for (const input of document.querySelectorAll("#inventory-body input")) {
    if (input.value) typed.set(input.dataset.sku, input.value);
  }
  const focused = document.activeElement?.closest?.("#inventory-body") ? document.activeElement.dataset.sku : null;

  const lowOnly = $("inv-low-only").checked;
  const products = d.products.filter((p) => !lowOnly || p.lowStock);
  const orphans = lowOnly ? [] : d.inventory.filter((i) => !i.inCatalog);

  const rows = products.map((p) => {
    const state = !p.active ? ["inactive", "Inactive"] : p.lowStock ? ["low", "Low"] : ["ok", "OK"];
    return h("tr", { class: (p.active ? "" : "inactive") + (changedSkus.has(p.sku) ? " flash" : "") },
      h("td", { class: "sku", text: p.sku }),
      h("td", { text: p.name }),
      h("td", { class: p.location ? "" : "muted", text: p.location || "—" }),
      h("td", { class: "num", text: fmtInt(p.onHand) }),
      h("td", { class: "num" + (p.reserved ? "" : " muted"), text: fmtInt(p.reserved) }),
      h("td", { class: "num", text: fmtInt(p.available) }),
      h("td", { class: "num", text: fmtInt(p.reorderThreshold) }),
      h("td", {}, h("span", { class: `pill ${state[0]}`, text: state[1] })),
      h("td", { class: "actions-col" }, p.active ? adjustControls(p.sku, typed.get(p.sku)) : h("span", { class: "muted", text: "—" })));
  });
  for (const item of orphans) {
    rows.push(h("tr", {},
      h("td", { class: "sku", text: item.sku }),
      h("td", { class: "muted", text: "Not in catalog" }),
      h("td", { class: "muted", text: "—" }),
      h("td", { class: "num", text: fmtInt(item.onHand) }),
      h("td", { class: "num", text: fmtInt(item.reserved) }),
      h("td", { class: "num", text: fmtInt(item.available) }),
      h("td", { class: "num muted", text: "—" }),
      h("td", {}, h("span", { class: "pill untracked", text: "No product" })),
      h("td", { class: "actions-col muted", text: "—" })));
  }

  $("inventory-body").replaceChildren(...(rows.length === 0
    ? [h("tr", {}, h("td", { class: "empty", colspan: 9, text: lowOnly ? "Nothing is low on stock." : "No products yet." }))]
    : rows));

  if (focused) document.querySelector(`#inventory-body input[data-sku="${CSS.escape(focused)}"]`)?.focus();
}

function adjustControls(sku, value) {
  const input = h("input", {
    type: "number", name: `adjust-${sku}`, min: 1, step: 1, placeholder: "Qty", "aria-label": `Quantity for ${sku}`, dataset: { sku },
  });
  if (value) input.value = value;
  const send = async (mode) => {
    // Runs `stock <SKU> <qty>` or `remove <SKU> <qty>`; the command checks the quantity.
    const result = await act("POST", "/api/stock", { sku, quantity: input.value.trim(), mode });
    input.toggleAttribute("aria-invalid", !result.ok);
    if (result.ok) {
      const fresh = document.querySelector(`#inventory-body input[data-sku="${CSS.escape(sku)}"]`);
      if (fresh) fresh.value = "";
    }
  };
  input.addEventListener("keydown", (e) => { if (e.key === "Enter") { e.preventDefault(); send("add"); } });
  return h("div", { class: "adjust" }, input,
    h("button", { class: "btn small", onclick: () => send("add"), text: "Add" }),
    h("button", { class: "btn small", onclick: () => send("remove"), text: "Remove" }));
}

function focusAdjust(sku) {
  location.hash = "#inventory";
  $("inv-low-only").checked = false;
  renderInventory(ui.data, new Set());
  requestAnimationFrame(() => document.querySelector(`#inventory-body input[data-sku="${CSS.escape(sku)}"]`)?.focus());
}

function renderProducts(d) {
  const showInactive = $("show-inactive").checked;
  const query = $("product-search").value.trim().toLowerCase();
  const rows = d.products
    .filter((p) => showInactive || p.active)
    .filter((p) => !query || p.name.toLowerCase().includes(query) || p.sku.toLowerCase().includes(query));

  $("products-body").replaceChildren(...(rows.length === 0
    ? [h("tr", {}, h("td", { class: "empty", colspan: 7, text: d.products.length === 0 ? "No products yet." : "No products match." }))]
    : rows.map((p) => h("tr", { class: p.active ? "" : "inactive" },
        h("td", { class: "sku", text: p.sku }),
        h("td", {}, p.name, p.description ? h("div", { class: "muted", text: p.description }) : null),
        h("td", { class: p.location ? "" : "muted", text: p.location || "—" }),
        h("td", { class: "num", text: fmtPrice(p.unitPrice) }),
        h("td", { class: "num", text: fmtInt(p.reorderThreshold) }),
        h("td", {}, h("span", { class: `pill ${p.active ? "ok" : "inactive"}`, text: p.active ? "Active" : "Inactive" })),
        h("td", { class: "actions-col" },
          h("button", { class: "btn small", onclick: () => openProduct(p), text: "Edit" }),
          p.active ? h("button", { class: "btn small link", onclick: () => deactivate(p), text: "Deactivate" }) : null)))));
}

const cap = (s) => s.charAt(0).toUpperCase() + s.slice(1);

// ---------------------------------------------------------------- orders

async function orderAction(order, action) {
  if (action === "cancel") {
    const yes = await confirmAction(`Cancel order #${order.id}?`,
      order.status === "backordered"
        ? "It is backordered, so no stock is held for it. This can't be undone."
        : `${linesText(order.lines)} goes back into available stock. This can't be undone.`,
      "Cancel order");
    if (!yes) return;
  }
  await act("POST", `/api/orders/${order.id}/${action}`, {});
}

function activeProducts() {
  return ui.data ? ui.data.products.filter((p) => p.active) : [];
}

function addLine(sku = "", quantity = 1) {
  const select = h("select", { name: "line-sku", "aria-label": "Product", required: true });
  const qty = h("input", { type: "number", name: "line-quantity", min: 1, step: 1, value: quantity, "aria-label": "Quantity" });
  const avail = h("div", { class: "avail" });
  const remove = h("button", { type: "button", class: "btn small ghost", "aria-label": "Remove line", text: "Remove" });
  const line = h("div", { class: "line" }, select, qty, remove, avail);

  const update = () => {
    const p = activeProducts().find((x) => x.sku === select.value);
    if (!p) { avail.textContent = ""; return; }
    const want = Number(qty.value) || 0;
    avail.textContent = `${fmtInt(p.available)} available${p.location ? ` · ${p.location}` : ""}`;
    avail.classList.toggle("short", want > p.available);
  };
  select.addEventListener("change", update);
  qty.addEventListener("input", update);
  remove.addEventListener("click", () => {
    if ($("order-lines").children.length > 1) line.remove();
    else { select.value = ""; qty.value = 1; update(); }
  });
  line.update = update;

  $("order-lines").append(line);
  fillOptions(select, sku);
  update();
  return line;
}

function fillOptions(select, keep) {
  const value = keep ?? select.value;
  select.replaceChildren(
    h("option", { value: "", text: "Choose a product…" }),
    ...activeProducts().map((p) => h("option", { value: p.sku, text: `${p.sku} — ${p.name}` })));
  select.value = activeProducts().some((p) => p.sku === value) ? value : "";
}

function refreshLineOptions() {
  for (const line of $("order-lines").children) {
    fillOptions(line.querySelector("select"));
    line.update();
  }
}

// Runs `order <customerId> <SKU>:<qty> ...`; the command checks every part.
async function submitOrder(event) {
  event.preventDefault();
  const customer = $("customer");
  const customerId = customer.value.trim();
  const lines = [...$("order-lines").children].map((line) => ({
    sku: line.querySelector("select").value,
    quantity: line.querySelector("input").value.trim(),
  }));

  const result = await act("POST", "/api/orders", { customerId, lines });
  customer.toggleAttribute("aria-invalid", !result.ok && /customer/i.test(result.message || ""));
  if (result.ok) {
    customer.value = "";
    $("order-lines").replaceChildren();
    addLine();
    ui.orderFilter = "all";
    renderOrders(ui.data);
  }
}

// ---------------------------------------------------------------- products

function openProduct(product) {
  ui.productMode = product ? "edit" : "new";
  $("product-dialog-title").textContent = product ? `Edit ${product.sku}` : "New product";
  $("product-save").textContent = product ? "Save changes" : "Create product";
  $("p-sku").value = product?.sku ?? "";
  $("p-sku").readOnly = Boolean(product);
  $("p-name").value = product?.name ?? "";
  $("p-description").value = product?.description ?? "";
  $("p-price").value = product?.unitPrice ?? 0;
  $("p-location").value = product?.location ?? "";
  $("p-threshold").value = product?.reorderThreshold ?? 0;
  $("product-error").textContent = "";
  $("product-dialog").showModal();
  (product ? $("p-name") : $("p-sku")).focus();
}

// Runs `product add` or `product edit <SKU>`, typing the form's values into its questions.
async function saveProduct(event) {
  event.preventDefault();
  const body = {
    sku: $("p-sku").value.trim(),
    name: $("p-name").value,
    description: $("p-description").value,
    unitPrice: $("p-price").value.trim() || "0",
    location: $("p-location").value,
    reorderThreshold: $("p-threshold").value.trim() || "0",
  };
  const result = await api(ui.productMode === "new" ? "POST" : "PUT", "/api/products", body);
  if (result.ok) {
    $("product-dialog").close();
    toast(result.message, true);
  } else {
    $("product-error").textContent = result.message;
  }
}

async function deactivate(product) {
  const yes = await confirmAction(`Deactivate ${product.sku}?`,
    `${product.name} stays in the catalog and its orders are kept, but it can't be ordered or restocked.`,
    "Deactivate");
  if (yes) await act("POST", "/api/products/deactivate", { sku: product.sku });
}

// ---------------------------------------------------------------- reports

async function loadReport(type) {
  ui.report = type;
  for (const chip of document.querySelectorAll("#report-tabs .chip")) {
    chip.setAttribute("aria-pressed", String(chip.dataset.report === type));
  }
  const result = await api("GET", `/api/reports/${type}`);
  $("report-text").textContent = result.ok ? result.text : result.message;
}

// ---------------------------------------------------------------- console

function consoleTone(text) {
  if (/^(Error|Rejected|Unknown command)|was not found|cannot be|is already|isn't|only works in/m.test(text)) return "bad";
  if (/created for|marked |cancelled\. Released|successfully/.test(text)) return "good";
  return "";
}

function consolePrint(kind, text, tone = "") {
  const log = $("console-log");
  log.append(h("div", { class: `${kind} ${tone}`.trim(), text }));
  log.scrollTop = log.scrollHeight;
}

async function runConsole(event) {
  event.preventDefault();
  const input = $("console-line");
  const line = input.value;
  if (!line.trim()) return;
  ui.history.push(line);
  ui.historyIndex = ui.history.length;
  input.value = "";
  consolePrint("cmd", line);

  const result = await api("POST", "/api/command", { line });
  if (result.message) consolePrint("out", result.message, result.ok ? consoleTone(result.message) : "bad");
}

function consoleHistory(event) {
  if (event.key !== "ArrowUp" && event.key !== "ArrowDown") return;
  event.preventDefault();
  ui.historyIndex = Math.max(0, Math.min(ui.history.length,
    ui.historyIndex + (event.key === "ArrowUp" ? -1 : 1)));
  event.target.value = ui.history[ui.historyIndex] ?? "";
}

// ---------------------------------------------------------------- start

function wire() {
  window.addEventListener("hashchange", showView);
  for (const button of document.querySelectorAll("[data-goto]")) {
    button.addEventListener("click", () => {
      location.hash = "#" + button.dataset.goto;
      if (button.dataset.focus) requestAnimationFrame(() => $(button.dataset.focus).focus());
    });
  }

  $("order-form").addEventListener("submit", submitOrder);
  $("add-line").addEventListener("click", () => addLine().querySelector("select").focus());
  $("order-search").addEventListener("input", () => renderOrders(ui.data));

  $("inv-low-only").addEventListener("change", () => renderInventory(ui.data, new Set()));

  $("new-product").addEventListener("click", () => openProduct(null));
  $("product-form").addEventListener("submit", saveProduct);
  $("product-cancel").addEventListener("click", () => $("product-dialog").close());
  $("show-inactive").addEventListener("change", () => renderProducts(ui.data));
  $("product-search").addEventListener("input", () => renderProducts(ui.data));

  for (const chip of document.querySelectorAll("#report-tabs .chip")) {
    chip.addEventListener("click", () => loadReport(chip.dataset.report));
  }

  $("console-form").addEventListener("submit", runConsole);
  $("console-line").addEventListener("keydown", consoleHistory);
  $("console-clear").addEventListener("click", () => $("console-log").replaceChildren());
  consolePrint("banner", "Warehouse Order Fulfillment. Try `report summary`, `status 1`, or `stock SKU-100 5`.");

  // Pick up changes made elsewhere (another tab, or the console app) while this page is open.
  setInterval(() => {
    if (document.visibilityState === "visible" && !document.querySelector("dialog[open]")) refresh();
  }, POLL_MS);
  document.addEventListener("visibilitychange", () => { if (document.visibilityState === "visible") refresh(); });
}

wire();
showView();
refresh().then(() => { if ($("order-lines").children.length === 0) addLine(); });
