-- Build input for a port using Lua 5.0. The application supplies award.
function score(points)
    if points < 0 then return 0 end
    return award(points + 1)
end
