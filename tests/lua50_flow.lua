-- Fixture for captured variables, a generic for loop and an open result list.
do
    local seed = 2
    function outer(step)
        return function(delta)
            seed = seed + delta
            return seed + step
        end
    end
end

function sum(records)
    local total = 0
    for key, value in records do
        total = total + value
    end
    return total
end

function pack(receiver, x, y)
    return {x .. y, -(x ^ 2), not y, receiver:read()}
end
