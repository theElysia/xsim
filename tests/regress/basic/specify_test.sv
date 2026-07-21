/// specify block path delay test
module specify_test;
    reg a, b;
    wire y;

    gate_with_delay uut (.a(a), .b(b), .y(y));

    initial begin
        a = 0; b = 0;
        #1 a = 1;   // y should change after #5 delay
        #1 a = 0;   // y should change after #5 delay
        #1 a = 1; b = 1;
        #10 $finish;
    end

    initial begin
        $monitor("t=%0d a=%b b=%b y=%b", $time, a, b, y);
    end
endmodule

module gate_with_delay (
    input  wire a, b,
    output wire y
);
    assign y = a & b;

    specify
        (a => y) = 5;
        (b => y) = 5;
    endspecify
endmodule
