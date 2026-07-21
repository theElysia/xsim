/// forever #N clock generator test
module forever_clock;
    reg clk;

    initial begin
        clk = 0;
        forever #1000 clk = ~clk;   // toggle every 1000 ticks
    end

    initial begin
        $monitor("t=%0d clk=%b", $time, clk);
        #5000;
        $finish;
    end
endmodule
