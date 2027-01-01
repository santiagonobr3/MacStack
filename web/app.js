const connectButton = document.querySelector("#connect-button");
const refreshButton = document.querySelector("#refresh-button");
const clearAllButton = document.querySelector("#clear-all-button");
const connectionStatus = document.querySelector("#connection-status");
const errorMessage = document.querySelector("#error-message");
const emptyState = document.querySelector("#empty-state");
const macroList = document.querySelector("#macro-list");
const rawData = document.querySelector("#raw-data");
const rawJson = document.querySelector("#raw-json");

const encoder = new TextEncoder();
const decoder = new TextDecoder();
const actionNames = [
  "Tap a key",
  "Hold a key",
  "Release all keys",
  "Click a mouse button",
  "Move the mouse",
  "Scroll the wheel",
  "Wait",
  "Start repeating steps",
  "End repeating steps",
  "Hold a mouse button",
  "Release a mouse button",
  "Press a key with modifiers",
  "Tap two keys together",
  "Hold two keys together",
];
const maxActions = 64;
const maxMacroNameBytes = 31;
const keyboardKeys = [
  { code: 0, name: "No key" },
  ...Array.from({ length: 26 }, (_, index) => ({
    code: index + 4,
    name: String.fromCharCode(65 + index),
  })),
  ...Array.from({ length: 10 }, (_, index) => ({
    code: index < 9 ? index + 30 : 39,
    name: String(index < 9 ? index + 1 : 0),
  })),
  { code: 40, name: "Enter" },
  { code: 41, name: "Escape" },
  { code: 42, name: "Backspace" },
  { code: 43, name: "Tab" },
  { code: 44, name: "Space" },
  { code: 45, name: "Minus" },
  { code: 46, name: "Equals" },
  { code: 47, name: "Left bracket" },
  { code: 48, name: "Right bracket" },
  { code: 49, name: "Backslash" },
  { code: 50, name: "# key (non-US)" },
  { code: 51, name: "Semicolon" },
  { code: 52, name: "Quote" },
  { code: 53, name: "Grave accent" },
  { code: 54, name: "Comma" },
  { code: 55, name: "Period" },
  { code: 56, name: "Slash" },
  { code: 57, name: "Caps lock" },
  ...Array.from({ length: 12 }, (_, index) => ({
    code: index + 58,
    name: `F${index + 1}`,
  })),
  { code: 73, name: "Insert" },
  { code: 74, name: "Home" },
  { code: 75, name: "Page up" },
  { code: 76, name: "Delete" },
  { code: 77, name: "End" },
  { code: 78, name: "Page down" },
  { code: 79, name: "Right arrow" },
  { code: 80, name: "Left arrow" },
  { code: 81, name: "Down arrow" },
  { code: 82, name: "Up arrow" },
  { code: 88, name: "Keypad Enter" },
];
const mouseButtons = [
  { code: 1, name: "Left" },
  { code: 2, name: "Right" },
  { code: 3, name: "Left + right" },
  { code: 4, name: "Middle" },
  { code: 5, name: "Left + middle" },
  { code: 6, name: "Right + middle" },
  { code: 7, name: "All buttons" },
];
const modifierKeys = [
  { bit: 1, name: "Left Ctrl" },
  { bit: 2, name: "Left Shift" },
  { bit: 4, name: "Left Alt" },
  { bit: 8, name: "Left OS key" },
  { bit: 16, name: "Right Ctrl" },
  { bit: 32, name: "Right Shift" },
  { bit: 64, name: "Right Alt" },
  { bit: 128, name: "Right OS key" },
];

let port = null;
let reader = null;
let readerTask = null;
let pendingResponse = null;
let lineBuffer = "";
let macroResponse = null;
let clearAllInProgress = false;

function setStatus(message, state = "") {
  connectionStatus.textContent = message;
  connectionStatus.dataset.state = state;
}

function setError(message) {
  errorMessage.textContent = message;
  errorMessage.hidden = false;
}

function clearError() {
  errorMessage.textContent = "";
  errorMessage.hidden = true;
}

function updateControls() {
  connectButton.textContent = port ? "Disconnect" : "Connect board";
  const busy = pendingResponse !== null || clearAllInProgress;
  const hasMacros = macroResponse?.slots.some((slot) =>
    slot.actions.length > 0 || (slot.name ?? "").length > 0) ?? false;
  refreshButton.disabled = port === null || busy;
  clearAllButton.disabled = port === null || busy || !hasMacros;
  macroList.querySelectorAll(".save-button").forEach((button) => {
    button.disabled = port === null || busy;
  });
  macroList.querySelectorAll(".busy-disabled, .editor-control").forEach((control) => {
    control.disabled =
      busy ||
      control.dataset.limitReached === "true" ||
      control.dataset.boundaryDisabled === "true";
  });
}

function finishPending(error, response) {
  if (pendingResponse === null) {
    return;
  }

  const pending = pendingResponse;
  pendingResponse = null;
  clearTimeout(pending.timeoutId);
  updateControls();

  if (error) {
    pending.reject(error);
  } else {
    pending.resolve(response);
  }
}

function extractMacroResponse(line) {
  for (let start = line.indexOf("{"); start !== -1; start = line.indexOf("{", start + 1)) {
    let depth = 0;
    let inString = false;
    let escaped = false;

    for (let index = start; index < line.length; index += 1) {
      const character = line[index];

      if (inString) {
        if (escaped) {
          escaped = false;
        } else if (character === "\\") {
          escaped = true;
        } else if (character === '"') {
          inString = false;
        }
        continue;
      }

      if (character === '"') {
        inString = true;
      } else if (character === "{") {
        depth += 1;
      } else if (character === "}") {
        depth -= 1;
        if (depth === 0) {
          try {
            const value = JSON.parse(line.slice(start, index + 1));
            if (value?.cmd === "get_macros" || value?.cmd === "set_macro") {
              return value;
            }
          } catch {
            break;
          }
        }
      }
    }
  }

  return null;
}

function processLine(line) {
  const response = extractMacroResponse(line);
  if (
    response === null ||
    pendingResponse === null ||
    response.cmd !== pendingResponse.expectedCommand
  ) {
    return;
  }

  if (response.cmd === "get_macros" && !Array.isArray(response.slots)) {
    finishPending(new Error("The board returned an invalid macro list."));
    return;
  }

  if (
    response.cmd === "set_macro" &&
    (!Number.isInteger(response.slot) || typeof response.success !== "boolean")
  ) {
    finishPending(new Error("The board returned an invalid save response."));
    return;
  }

  if (response.cmd === "set_macro" && !response.success) {
    finishPending(new Error("The board rejected the macro. It may be invalid or a macro may be running."));
    return;
  }

  finishPending(null, response);
}

function processText(text) {
  lineBuffer += text;
  let newlineIndex = lineBuffer.indexOf("\n");

  while (newlineIndex !== -1) {
    processLine(lineBuffer.slice(0, newlineIndex).trim());
    lineBuffer = lineBuffer.slice(newlineIndex + 1);
    newlineIndex = lineBuffer.indexOf("\n");
  }

  if (lineBuffer.length > 65536) {
    lineBuffer = "";
    if (pendingResponse !== null) {
      finishPending(new Error("Serial input exceeded the expected response size."));
    }
  }
}

async function readFromPort(currentPort) {
  const activeReader = currentPort.readable.getReader();
  reader = activeReader;
  let readFailure = null;

  try {
    while (true) {
      const { value, done } = await activeReader.read();
      if (done) {
        break;
      }
      processText(decoder.decode(value, { stream: true }));
    }
  } catch (error) {
    readFailure = error;
  } finally {
    activeReader.releaseLock();
    if (reader === activeReader) {
      reader = null;
    }
  }

  if (port === currentPort) {
    port = null;
    finishPending(
      new Error(readFailure
        ? `Serial connection lost: ${readFailure.message}`
        : "Serial connection closed."),
    );
    updateControls();

    if (readFailure) {
      setStatus("Connection lost", "error");
      setError(`Serial connection lost: ${readFailure.message}`);
    } else {
      setStatus("Connection closed");
    }

    try {
      await currentPort.close();
    } catch (error) {
      setError(
        `${readFailure ? `Serial connection lost: ${readFailure.message}. ` : ""}` +
        `Could not close the serial port: ${error.message}`,
      );
    }
  }
}

async function connect() {
  clearError();

  if (!("serial" in navigator)) {
    setError("Web Serial is unavailable. Open this page in a supported desktop browser.");
    return;
  }

  let selectedPort;
  try {
    selectedPort = await navigator.serial.requestPort();
    await selectedPort.open({ baudRate: 115200 });
    port = selectedPort;
    lineBuffer = "";
    readerTask = readFromPort(selectedPort);
    setStatus("Connected over USB CDC", "connected");
    updateControls();
    await requestMacros();
  } catch (error) {
    if (selectedPort?.readable) {
      await selectedPort.close().catch(() => {});
    }
    setStatus("Not connected");
    setError(`Could not connect: ${error.message}`);
  }
}

async function disconnect() {
  const currentPort = port;
  if (currentPort === null) {
    return;
  }

  port = null;
  finishPending(new Error("Disconnected before the macro list arrived."));
  updateControls();
  setStatus("Disconnecting…");

  try {
    if (reader !== null) {
      await reader.cancel();
    }
    if (readerTask !== null) {
      await readerTask;
      readerTask = null;
    }
    await currentPort.close();
    setStatus("Not connected");
  } catch (error) {
    setStatus("Disconnect failed", "error");
    setError(`Could not disconnect cleanly: ${error.message}`);
  } finally {
    updateControls();
  }
}

function waitForResponse(expectedCommand) {
  return new Promise((resolve, reject) => {
    const timeoutId = setTimeout(() => {
      finishPending(new Error(`Timed out waiting for the board's ${expectedCommand} response.`));
    }, 8000);

    pendingResponse = { expectedCommand, resolve, reject, timeoutId };
    updateControls();
  });
}

async function sendCommand(command, expectedCommand) {
  if (port === null || pendingResponse !== null) {
    throw new Error("Connect to the board before sending a command.");
  }

  const responsePromise = waitForResponse(expectedCommand);
  let writer = null;

  try {
    writer = port.writable.getWriter();
    await writer.write(encoder.encode(`${JSON.stringify(command)}\n`));
  } catch (error) {
    finishPending(new Error(`Could not send the request: ${error.message}`));
  } finally {
    writer?.releaseLock();
  }

  return responsePromise;
}

async function requestMacros() {
  if (port === null || pendingResponse !== null) {
    return;
  }

  clearError();
  setStatus("Requesting macros…", "connected");
  try {
    const response = await sendCommand({ cmd: "get_macros" }, "get_macros");
    renderMacros(response);
    setStatus(`Loaded ${response.slots.length} buttons`, "connected");
  } catch (error) {
    setStatus("Request failed", "error");
    setError(error.message);
  }
}

function keyName(code) {
  return keyboardKeys.find((key) => key.code === code)?.name ?? `HID key ${code}`;
}

function mouseButtonName(mask) {
  return mouseButtons.find((button) => button.code === mask)?.name ??
    `Mouse button mask ${mask}`;
}

function modifierName(mask) {
  const names = modifierKeys
    .filter((modifier) => (mask & modifier.bit) !== 0)
    .map((modifier) => modifier.name);
  return names.length > 0 ? names.join(" + ") : "No modifiers";
}

function formatSeconds(milliseconds) {
  return `${Number((milliseconds / 1000).toFixed(3))} s`;
}

function describeAction(action) {
  const firstKey = keyName(action.a);
  const secondKey = keyName(action.b);

  switch (action.type) {
    case 0:
      return `Tap ${firstKey}`;
    case 1:
      return `Hold ${firstKey}`;
    case 2:
      return "Release all keys";
    case 3:
      return `Click ${mouseButtonName(action.a)} mouse button`;
    case 4:
      return `Move mouse horizontally ${action.a}, vertically ${action.b}`;
    case 5:
      return `Scroll vertically ${action.a}, horizontally ${action.b}`;
    case 6:
      return `Wait ${formatSeconds(action.a)}`;
    case 7:
      return action.a === 0
        ? "Repeat the following steps forever"
        : `Repeat the following steps ${action.a} times`;
    case 8:
      return "Finish repeating steps";
    case 9:
      return `Hold ${mouseButtonName(action.a)} mouse button`;
    case 10:
      return `Release ${mouseButtonName(action.a)} mouse button`;
    case 11:
      return `Press ${secondKey} with ${modifierName(action.a)}`;
    case 12:
      return `Tap ${firstKey} and ${secondKey} together`;
    case 13:
      return `Hold ${firstKey} and ${secondKey} together`;
    default:
      return `Unknown action ${action.type}`;
  }
}

function validateActions(actions) {
  if (actions.length > maxActions) {
    return `A macro can contain at most ${maxActions} actions.`;
  }

  const loops = [];
  for (let index = 0; index < actions.length; index += 1) {
    const action = actions[index];
    const numberInRange = (value, minimum, maximum) =>
      Number.isInteger(value) && value >= minimum && value <= maximum;

    if (
      !Number.isInteger(action.type) ||
      !numberInRange(action.a, -32768, 32767) ||
      !numberInRange(action.b, -32768, 32767)
    ) {
      return `Action ${index + 1} must contain integer values for type, A, and B.`;
    }

    let valid = false;
    switch (action.type) {
      case 0:
      case 1:
      case 2:
        valid = numberInRange(action.a, 0, 255);
        break;
      case 3:
      case 9:
      case 10:
        valid = numberInRange(action.a, 1, 7) &&
          (action.type === 3 || action.b === 0);
        break;
      case 4:
        valid = numberInRange(action.a, -32767, 32767) &&
          numberInRange(action.b, -32767, 32767);
        break;
      case 5:
        valid = numberInRange(action.a, -32767, 32767) &&
          numberInRange(action.b, -32767, 32767);
        break;
      case 6:
        valid = numberInRange(action.a, 0, 30000);
        break;
      case 7:
        valid = action.a >= 0 && action.b === 0;
        if (valid) {
          if (loops.length >= 4) {
            return "Macros support at most four nested loops.";
          }
          loops.push(index);
        }
        break;
      case 8:
        valid = action.a === 0 && action.b === 0 && loops.length > 0;
        if (valid) {
          const startIndex = loops.pop();
          if (index === startIndex + 1) {
            return `Loop actions ${startIndex + 1} and ${index + 1} cannot be empty.`;
          }
        }
        break;
      case 11:
        valid = numberInRange(action.a, 0, 255) &&
          numberInRange(action.b, 1, 255);
        break;
      case 12:
      case 13:
        valid = numberInRange(action.a, 1, 255) &&
          numberInRange(action.b, 1, 255) &&
          action.a !== action.b;
        break;
      default:
        return `Action ${index + 1} has an unknown type.`;
    }

    if (!valid) {
      return `Action ${index + 1} has invalid values for ${actionNames[action.type]}.`;
    }
  }

  return loops.length === 0 ? null : "Every loop start must have a matching loop end.";
}

function createField(labelText, input) {
  const label = document.createElement("label");
  label.className = "editor-field";

  const labelContent = document.createElement("span");
  labelContent.textContent = labelText;
  label.append(labelContent, input);
  return label;
}

function createNumberField(label, action, field, index, { min, max }) {
  const input = document.createElement("input");
  input.className = "editor-input editor-control";
  input.type = "number";
  input.step = "1";
  input.value = String(action[field]);
  input.setAttribute("aria-label", `Action ${index + 1} ${label}`);
  if (min !== undefined) input.min = String(min);
  if (max !== undefined) input.max = String(max);
  input.addEventListener("input", () => {
    action[field] = input.value === "" ? Number.NaN : Number(input.value);
  });
  return createField(label, input);
}

function createSelectField(label, action, field, index, options) {
  const select = document.createElement("select");
  select.className = "editor-input editor-control";
  select.setAttribute("aria-label", `Action ${index + 1} ${label}`);

  const availableOptions = [...options];
  if (!availableOptions.some((option) => option.code === action[field])) {
    availableOptions.push({
      code: action[field],
      name: `Unknown key (${action[field]})`,
    });
  }

  for (const optionData of availableOptions) {
    const option = document.createElement("option");
    option.value = String(optionData.code);
    option.textContent = optionData.name;
    select.append(option);
  }

  select.value = String(action[field]);
  select.addEventListener("change", () => {
    action[field] = Number(select.value);
  });
  return createField(label, select);
}

function createModifierField(action, index) {
  const field = document.createElement("fieldset");
  field.className = "modifier-field";
  const checkboxes = [];

  const legend = document.createElement("legend");
  legend.textContent = "Hold these modifiers";
  field.append(legend);

  for (const modifier of modifierKeys) {
    const label = document.createElement("label");
    label.className = "modifier-option";

    const checkbox = document.createElement("input");
    checkbox.className = "editor-control";
    checkbox.type = "checkbox";
    checkbox.checked = (action.a & modifier.bit) !== 0;
    checkbox.setAttribute("aria-label", `Action ${index + 1} ${modifier.name}`);
    checkboxes.push({ checkbox, bit: modifier.bit });
    checkbox.addEventListener("change", () => {
      action.a = checkboxes.reduce(
        (mask, item) => mask | (item.checkbox.checked ? item.bit : 0),
        0,
      );
    });

    const name = document.createElement("span");
    name.textContent = modifier.name;
    label.append(checkbox, name);
    field.append(label);
  }

  return field;
}

function actionHint(type) {
  switch (type) {
    case 0:
    case 1:
      return "Choose the keyboard key to tap or hold.";
    case 2:
      return "Releases every key that is currently held.";
    case 3:
    case 9:
    case 10:
      return "Choose a mouse button. Multiple buttons can be held together.";
    case 4:
      return "Negative values move left or up; positive values move right or down. " +
        "Large moves are split into multiple reports.";
    case 5:
      return "Negative values scroll down or left; positive values scroll up or right. " +
        "Large scrolls are split into multiple reports.";
    case 6:
      return "Pause the macro for the selected amount of time.";
    case 7:
      return "Use 0 to repeat forever. Add an End repeating steps item after the steps to repeat.";
    case 8:
      return "Marks the end of the steps to repeat.";
    case 11:
      return "Choose a key and any modifier keys to hold with it.";
    case 12:
    case 13:
      return "Choose two different keyboard keys.";
    default:
      return "";
  }
}

function defaultAction(type) {
  const defaults = [
    { type: 0, a: 4, b: 0 },
    { type: 1, a: 4, b: 0 },
    { type: 2, a: 0, b: 0 },
    { type: 3, a: 1, b: 0 },
    { type: 4, a: 0, b: 0 },
    { type: 5, a: 0, b: 0 },
    { type: 6, a: 100, b: 0 },
    { type: 7, a: 2, b: 0 },
    { type: 8, a: 0, b: 0 },
    { type: 9, a: 1, b: 0 },
    { type: 10, a: 1, b: 0 },
    { type: 11, a: 2, b: 4 },
    { type: 12, a: 4, b: 5 },
    { type: 13, a: 4, b: 5 },
  ];
  return { ...defaults[type] };
}

function createActionFields(action, index) {
  const fields = document.createElement("div");
  fields.className = "action-fields";

  switch (action.type) {
    case 0:
    case 1:
      fields.append(createSelectField("Key", action, "a", index, keyboardKeys));
      break;
    case 3:
    case 9:
    case 10:
      fields.append(createSelectField("Mouse button", action, "a", index, mouseButtons));
      break;
    case 4:
      fields.append(
        createNumberField("Move horizontally", action, "a", index, { min: -32767, max: 32767 }),
        createNumberField("Move vertically", action, "b", index, { min: -32767, max: 32767 }),
      );
      break;
    case 5:
      fields.append(
        createNumberField("Vertical scroll steps", action, "a", index, { min: -32767, max: 32767 }),
        createNumberField("Horizontal scroll steps", action, "b", index, { min: -32767, max: 32767 }),
      );
      break;
    case 6:
      {
        const input = document.createElement("input");
        input.className = "editor-input editor-control";
        input.type = "number";
        input.min = "0";
        input.max = "30";
        input.step = "0.001";
        input.value = String(Number((action.a / 1000).toFixed(3)));
        input.setAttribute("aria-label", `Action ${index + 1} wait (seconds)`);
        input.addEventListener("input", () => {
          action.a = input.value === ""
            ? Number.NaN
            : Math.round(Number(input.value) * 1000);
        });
        fields.append(createField("Wait (seconds)", input));
      }
      break;
    case 7:
      fields.append(
        createNumberField("Number of repeats (0 = forever)", action, "a", index, { min: 0, max: 32767 }),
      );
      break;
    case 11:
      fields.append(
        createModifierField(action, index),
        createSelectField("Key", action, "b", index, keyboardKeys),
      );
      break;
    case 12:
    case 13:
      fields.append(
        createSelectField("First key", action, "a", index, keyboardKeys),
        createSelectField("Second key", action, "b", index, keyboardKeys),
      );
      break;
    default:
      break;
  }

  return fields;
}

function appendActionList(card, actions) {
  if (actions.length === 0) {
    const empty = document.createElement("p");
    empty.className = "no-actions";
    empty.textContent = "No steps yet";
    card.append(empty);
    return;
  }

  const list = document.createElement("ol");
  list.className = "action-list";

  for (const action of actions) {
    const item = document.createElement("li");
    const validAction =
      Number.isInteger(action.type) &&
      Number.isInteger(action.a) &&
      Number.isInteger(action.b);
    item.textContent = validAction
      ? describeAction(action)
      : "Invalid action data";
    list.append(item);
  }

  card.append(list);
}

function createCardHeading(buttonNumber, buttonName, countText, actionButton) {
  const heading = document.createElement("div");
  heading.className = "card-heading";

  const title = document.createElement("h2");
  title.textContent = buttonName
    ? `Button ${buttonNumber}: ${buttonName}`
    : `Button ${buttonNumber}`;

  const controls = document.createElement("div");
  controls.className = "card-controls";

  const count = document.createElement("span");
  count.className = "action-count";
  count.textContent = countText;
  controls.append(count, actionButton);
  heading.append(title, controls);

  return heading;
}

function renderActionEditor(card, slot) {
  const draft = slot.actions.map(({ type, a, b }) => ({ type, a, b }));
  let nameDraft = slot.name ?? "";
  const editor = document.createElement("div");
  editor.className = "macro-editor";
  const rows = document.createElement("div");
  rows.className = "editor-rows";

  const nameInput = document.createElement("input");
  nameInput.className = "editor-input editor-control";
  nameInput.type = "text";
  nameInput.maxLength = maxMacroNameBytes;
  nameInput.value = nameDraft;
  nameInput.placeholder = "Optional button name";
  nameInput.setAttribute("aria-label", `Button ${slot.slot} name`);
  nameInput.addEventListener("input", () => {
    nameDraft = nameInput.value;
  });

  const nameHint = document.createElement("p");
  nameHint.className = "name-hint";
  nameHint.textContent =
    `Optional. Up to ${maxMacroNameBytes} UTF-8 bytes; leave blank to show Button ${slot.slot}.`;

  const addButton = document.createElement("button");
  addButton.className = "button button-secondary button-small editor-control add-step-button";
  addButton.type = "button";
  addButton.textContent = "Add step";

  const saveButton = document.createElement("button");
  saveButton.className = "button button-primary button-small save-button";
  saveButton.type = "button";
  saveButton.textContent = "Save to board";

  const cancelButton = document.createElement("button");
  cancelButton.className = "button button-secondary button-small editor-control";
  cancelButton.type = "button";
  cancelButton.textContent = "Discard changes";

  function renderRows() {
    rows.replaceChildren();

    draft.forEach((action, index) => {
      const row = document.createElement("div");
      row.className = "action-editor-row";

      const rowHeading = document.createElement("div");
      rowHeading.className = "action-editor-heading";
      const stepNumber = document.createElement("span");
      stepNumber.className = "step-number";
      stepNumber.textContent = `Step ${index + 1}`;

      const typeSelect = document.createElement("select");
      typeSelect.className = "editor-input editor-control action-type-select";
      typeSelect.setAttribute("aria-label", `Step ${index + 1} action`);
      actionNames.forEach((name, type) => {
        const option = document.createElement("option");
        option.value = String(type);
        option.textContent = name;
        typeSelect.append(option);
      });
      typeSelect.value = String(action.type);
      typeSelect.addEventListener("change", () => {
        draft[index] = defaultAction(Number(typeSelect.value));
        renderRows();
      });

      const removeButton = document.createElement("button");
      removeButton.className = "button button-secondary button-small remove-button editor-control";
      removeButton.type = "button";
      removeButton.textContent = "Remove step";
      removeButton.setAttribute("aria-label", `Remove step ${index + 1}`);
      removeButton.addEventListener("click", () => {
        draft.splice(index, 1);
        renderRows();
      });

      const stepControls = document.createElement("div");
      stepControls.className = "step-controls";

      for (const [label, offset] of [["Move up", -1], ["Move down", 1]]) {
        const targetIndex = index + offset;
        const moveButton = document.createElement("button");
        moveButton.className = "button button-secondary button-small move-step-button editor-control";
        moveButton.type = "button";
        moveButton.textContent = label;
        moveButton.setAttribute("aria-label", `${label} step ${index + 1}`);
        moveButton.dataset.boundaryDisabled = String(
          targetIndex < 0 || targetIndex >= draft.length,
        );
        moveButton.addEventListener("click", () => {
          const [movedAction] = draft.splice(index, 1);
          draft.splice(targetIndex, 0, movedAction);
          renderRows();
        });
        stepControls.append(moveButton);
      }

      stepControls.append(removeButton);
      rowHeading.append(stepNumber, typeSelect, stepControls);
      row.append(rowHeading, createActionFields(action, index));

      const hint = document.createElement("p");
      hint.className = "action-hint";
      hint.textContent = actionHint(action.type);
      row.append(hint);
      rows.append(row);
    });

    addButton.dataset.limitReached = String(draft.length >= maxActions);
    updateControls();
  }

  addButton.addEventListener("click", () => {
    if (draft.length < maxActions) {
      draft.push(defaultAction(0));
      renderRows();
    }
  });

  saveButton.addEventListener("click", () => {
    const validationError = validateActions(draft);
    if (validationError) {
      setError(validationError);
      return;
    }
    const name = nameDraft.trim();
    if (encoder.encode(name).length > maxMacroNameBytes) {
      setError(`Button names must be ${maxMacroNameBytes} UTF-8 bytes or fewer.`);
      return;
    }
    void saveMacro(slot.slot, draft, name);
  });

  cancelButton.addEventListener("click", () => {
    if (macroResponse !== null) {
      renderMacros(macroResponse);
    }
  });

  const toolbar = document.createElement("div");
  toolbar.className = "editor-toolbar";
  toolbar.append(addButton, saveButton, cancelButton);

  const help = document.createElement("p");
  help.className = "editor-help";
  help.textContent =
    "Steps run from top to bottom. Reorder them with Move up or Move down; saving replaces this button's macro.";

  editor.append(
    help,
    createField("Button name", nameInput),
    nameHint,
    rows,
    toolbar,
  );
  renderRows();
  const editingLabel = document.createElement("span");
  editingLabel.className = "action-count";
  editingLabel.textContent = "Editing";
  card.replaceChildren(
    createCardHeading(slot.slot, "", `${draft.length} steps`, editingLabel),
    editor,
  );
  updateControls();
}

function renderMacroCard(slot) {
  if (
    !Number.isInteger(slot.slot) ||
    !Array.isArray(slot.actions) ||
    (slot.name !== undefined && typeof slot.name !== "string")
  ) {
    throw new Error("The board returned malformed button data.");
  }

  const card = document.createElement("article");
  card.className = "macro-card";

  const editButton = document.createElement("button");
  editButton.className = "button button-secondary button-small edit-button busy-disabled";
  editButton.type = "button";
  editButton.textContent = "Edit";
  editButton.setAttribute("aria-label", `Edit button ${slot.slot}`);
  editButton.addEventListener("click", () => renderActionEditor(card, slot));

  card.append(
    createCardHeading(
      slot.slot,
      slot.name ?? "",
      `${slot.actions.length} ${slot.actions.length === 1 ? "step" : "steps"}`,
      editButton,
    ),
  );
  appendActionList(card, slot.actions);
  return card;
}

function actionsMatch(left, right) {
  return left.length === right.length &&
    left.every((action, index) =>
      action.type === right[index].type &&
      action.a === right[index].a &&
      action.b === right[index].b);
}

async function saveMacro(slot, actions, name) {
  if (port === null || pendingResponse !== null) {
    return;
  }

  clearError();
  setStatus(`Saving button ${slot}…`, "connected");

  try {
    const submittedActions = actions.map(({ type, a, b }) => ({ type, a, b }));
    const result = await sendCommand(
      { cmd: "set_macro", slot, name, actions: submittedActions },
      "set_macro",
    );

    if (result.slot !== slot) {
      throw new Error("The board acknowledged a different button.");
    }

    setStatus(`Saved button ${slot}; verifying…`, "connected");
    const response = await sendCommand({ cmd: "get_macros" }, "get_macros");
    renderMacros(response);

    const savedSlot = response.slots.find((entry) => entry.slot === slot);
    if (
      savedSlot === undefined ||
      !actionsMatch(submittedActions, savedSlot.actions) ||
      savedSlot.name !== name
    ) {
      throw new Error("The board did not return the macro and name that were just saved.");
    }

    setStatus(`Saved button ${slot}`, "connected");
  } catch (error) {
    setStatus("Save failed", "error");
    setError(error.message);
  }
}

async function removeAllMacros() {
  if (port === null || pendingResponse !== null || clearAllInProgress || macroResponse === null) {
    return;
  }

  const slots = macroResponse.slots.filter((slot) =>
    slot.actions.length > 0 || (slot.name ?? "").length > 0);
  if (slots.length === 0) {
    return;
  }

  if (!window.confirm(
    `Remove every macro and name from ${slots.length} button${slots.length === 1 ? "" : "s"}? This cannot be undone.`,
  )) {
    return;
  }

  clearError();
  clearAllInProgress = true;
  updateControls();

  try {
    for (let index = 0; index < slots.length; index += 1) {
      const slot = slots[index];
      setStatus(`Removing macro from button ${slot.slot} (${index + 1}/${slots.length})…`, "connected");
      const result = await sendCommand(
        { cmd: "set_macro", slot: slot.slot, name: "", actions: [] },
        "set_macro",
      );

      if (result.slot !== slot.slot) {
        throw new Error(`The board acknowledged the wrong button while clearing button ${slot.slot}.`);
      }
    }

    setStatus("Verifying cleared buttons…", "connected");
    const response = await sendCommand({ cmd: "get_macros" }, "get_macros");
    renderMacros(response);

    const remaining = response.slots.filter((slot) =>
      slot.actions.length > 0 || (slot.name ?? "").length > 0);
    if (remaining.length > 0) {
      throw new Error(
        `The board still has macros or names in buttons ${remaining.map((slot) => slot.slot).join(", ")}.`,
      );
    }

    setStatus("All buttons are clear", "connected");
  } catch (error) {
    setStatus("Remove incomplete", "error");
    setError(
      `Could not remove all macros: ${error.message} Some buttons may already have been cleared; load macros to check the board.`,
    );
  } finally {
    clearAllInProgress = false;
    updateControls();
  }
}

function renderMacros(response) {
  macroResponse = response;
  const slots = [...response.slots].sort((left, right) => left.slot - right.slot);
  macroList.replaceChildren();

  for (const slot of slots) {
    macroList.append(renderMacroCard(slot));
  }

  emptyState.hidden = true;
  rawData.hidden = false;
  rawJson.textContent = JSON.stringify(response, null, 2);
  updateControls();
}

connectButton.addEventListener("click", () => {
  if (port === null) {
    void connect();
  } else {
    void disconnect();
  }
});

refreshButton.addEventListener("click", () => {
  void requestMacros();
});

clearAllButton.addEventListener("click", () => {
  void removeAllMacros();
});

if (!("serial" in navigator)) {
  setError("Web Serial is unavailable. Open this page in a supported desktop browser.");
  connectButton.disabled = true;
}
