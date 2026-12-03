#!/usr/bin/env python3
"""Regenerate the deterministic, randomized arithmetic graph fixture."""

from pathlib import Path
import random


SEED = 0x42464752415048
GRAPH_COUNT = 24
FIRST_ASSET_ID = 8_100_000
FIRST_GRAPH_ID = 8_100_001
FIRST_PIN_ID = 8_200_000
FIRST_NODE_ID = 8_300_000


def generate() -> str:
    rng = random.Random(SEED)
    lines = [
        "bitforge-source 2",
        f'asset {FIRST_ASSET_ID} library "Seeded randomized differential graphs"',
    ]
    next_pin = FIRST_PIN_ID + 1

    def pin(kind: str, name: str, type_name: str = "", default: str = "") -> int:
        nonlocal next_pin
        result = next_pin
        next_pin += 1
        lines.extend((f'    pin {result} {kind} "{name}" "{type_name}" "{default}"', "    endpin"))
        return result

    for index in range(GRAPH_COUNT):
        graph_id = FIRST_GRAPH_ID + index
        node_id = FIRST_NODE_ID + index * 1000 + 10
        lines.append(f'graph {graph_id} function "Randomized arithmetic {index:02d}"')
        entry = node_id
        node_id += 1
        lines.append(f'  node {entry} "entry"')
        exec_out = next_pin
        next_pin += 1
        lines.extend((f'    pin {exec_out} exec-out "then" "" ""', "    endpin"))
        argument = next_pin
        next_pin += 1
        lines.extend((f'    pin {argument} data-out "value" "i32" ""',
                      '      meta "index" "0"', "    endpin"))
        lines.append("  endnode")

        operations = []
        operation_count = rng.randint(4, 12)
        for _ in range(operation_count):
            operation = rng.choice(("add", "subtract", "multiply"))
            constant = rng.randint(-2, 2) if operation == "multiply" else rng.randint(-4, 4)
            operations.append((node_id, operation, str(constant)))
            lines.append(f'  node {node_id} "{operation}"')
            left = pin("data-in", "left", "i32")
            right = pin("data-in", "right", "i32", str(constant))
            output = pin("data-out", "value", "i32")
            lines.append("  endnode")
            operations[-1] += (left, right, output)
            node_id += 1

        return_node = node_id
        lines.append(f'  node {return_node} "return"')
        exec_in = pin("exec-in", "in")
        result = pin("data-in", "value", "i32")
        lines.append("  endnode")
        lines.append(f"  edge {exec_out} {exec_in}")
        lines.append(f"  edge {argument} {operations[0][3]}")
        for left_op, right_op in zip(operations, operations[1:]):
            lines.append(f"  edge {left_op[5]} {right_op[3]}")
        lines.append(f"  edge {operations[-1][5]} {result}")
        lines.append("endgraph")
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    destination = (Path(__file__).resolve().parents[2] / "Samples" / "BitForgeScripting" /
                   "Randomized" / "DifferentialArithmetic.bf")
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_text(generate(), encoding="utf-8")
