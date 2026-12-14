import type { Project } from './types';

export const examples: Project[] = [
  {
    name: 'Hello World',
    entry: 'main.cmltn',
    files: [
      {
        path: 'main.cmltn',
        content: `main () {\n    !print("Hello, Camelthon!"),\n}\n`,
      },
    ],
  },
  {
    name: 'Variables and values',
    entry: 'main.cmltn',
    files: [
      {
        path: 'main.cmltn',
        content: `main () {\n    val name = "Camelthon",\n    val items = ["lexer", "parser", "interpreter"],\n    var count = 0,\n\n    !print("Language:"),\n    !print(name),\n    !print("First stage:"),\n    !print(items[0]),\n\n    loop (3) {\n        count = count + 1,\n    }\n    !print("Loop count:"),\n    !print(count),\n}\n`,
      },
    ],
  },
  {
    name: 'Functions and recursion',
    entry: 'main.cmltn',
    files: [
      {
        path: 'main.cmltn',
        content: `fact (n) {\n    if (n <= 1) {\n        return 1,\n    }\n    return n * fact(n - 1),\n}\n\nmain () {\n    !print("factorial(6):"),\n    !print(fact(6)),\n}\n`,
      },
    ],
  },
  {
    name: 'FizzBuzz',
    entry: 'main.cmltn',
    files: [
      {
        path: 'main.cmltn',
        content: `fizzbuzz (n) {\n    var i = 1,\n    while (i <= n) {\n        if (i % 15 == 0) {\n            !print("FizzBuzz"),\n        }\n        ifelse (i % 3 == 0) {\n            !print("Fizz"),\n        }\n        ifelse (i % 5 == 0) {\n            !print("Buzz"),\n        }\n        else {\n            !print(i),\n        }\n        i = i + 1,\n    }\n}\n\nmain () {\n    fizzbuzz(20),\n}\n`,
      },
    ],
  },
  {
    name: 'Loops and control flow',
    entry: 'main.cmltn',
    files: [
      {
        path: 'main.cmltn',
        content: `main () {\n    var i = 0,\n    while (i < 5) {\n        if (i == 3) {\n            !print("three"),\n        }\n        else {\n            !print(i),\n        }\n        i = i + 1,\n    }\n\n    val ok = true,\n    if (ok and (1 < 2)) {\n        !print("conditions work"),\n    }\n}\n`,
      },
    ],
  },
  {
    name: 'Multiple files (uses)',
    entry: 'main.cmltn',
    files: [
      {
        path: 'main.cmltn',
        content: `uses (\n    "/lib/math.cmltn",\n),\n\nmain () {\n    !print(math.add(20, 22)),\n    !print(math.double(7)),\n}\n`,
      },
      {
        path: 'lib/math.cmltn',
        content: `add (a, b) {\n    return a + b,\n}\n\ndouble (n) {\n    return n * 2,\n}\n`,
      },
    ],
  },
  {
    name: 'Lists and strings',
    entry: 'main.cmltn',
    files: [
      {
        path: 'main.cmltn',
        content: `main () {\n    val parts = ["Camel", "thon"],\n    val name = parts[0] + parts[1],\n    val nums = [10, 20, 30],\n\n    !print(name),\n    !print(parts[1]),\n    !print(nums[1]),\n    !print(name + "!"),\n}\n`,
      },
    ],
  },
];

export const defaultProject = examples[0];
