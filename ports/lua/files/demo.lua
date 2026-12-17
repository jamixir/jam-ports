-- Draws the Mandelbrot set with letters, then keeps a diary in a file until it is stopped.
print(_VERSION .. " on JAM, started on " .. os.date("%Y-%m-%d %H:%M:%S"))

local letters = " .:-=+*#%@ "
for y = -12, 12 do
  local line = {}
  for x = -39, 20 do
    local cr, ci, zr, zi, n = x / 20, y / 10, 0, 0, 0
    while n < 40 and zr * zr + zi * zi < 4 do
      zr, zi, n = zr * zr - zi * zi + cr, 2 * zr * zi + ci, n + 1
    end
    line[#line + 1] = letters:sub(n // 4 + 1, n // 4 + 1)
  end
  print(table.concat(line))
end

local primes = {}
local function is_prime(n)
  for _, p in ipairs(primes) do
    if p * p > n then return true end
    if n % p == 0 then return false end
  end
  return true
end

local n = 2
while true do
  local before = #primes
  for _ = 1, 20000 do
    if is_prime(n) then primes[#primes + 1] = n end
    n = n + 1
  end
  local diary = assert(io.open("diary.txt", "a"))
  diary:write(string.format("%s: %d primes up to %d\n", os.date("%H:%M:%S"), #primes, n - 1))
  diary:close()
  local lines = 0
  for _ in io.lines("diary.txt") do lines = lines + 1 end
  print(string.format("%d new primes, the last is %d; %d lines in the diary", #primes - before, primes[#primes], lines))
end
